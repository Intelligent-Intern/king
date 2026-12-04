// Loopback-only reference server and verified HTTP/2 and HTTP/3 load client.
package main

import (
	"bytes"
	"context"
	"crypto/tls"
	"crypto/x509"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"os"
	"slices"
	"sort"
	"sync"
	"sync/atomic"
	"time"

	quic "github.com/quic-go/quic-go"
	"github.com/quic-go/quic-go/http3"
)

var (
	port     = flag.Int("port", 0, "loopback port")
	proto    = flag.String("proto", "h2", "h2 or h3")
	cert     = flag.String("cert", "", "test CA/server certificate")
	key      = flag.String("key", "", "server private key")
	mode     = flag.String("mode", "fast", "serve, fast, mixed, wait or handshake")
	hybrid   = flag.Bool("hybrid", false, "offer only X25519MLKEM768")
	count    = flag.Int("n", 512, "requests")
	parallel = flag.Int("c", 32, "maximum outstanding requests")
	rate     = flag.Int("rate", 500, "mixed requests per second")
	workload = flag.String("workload", "", "optional JSON paths and byte-exact response fixtures for fast mode")
	small    = bytes.Repeat([]byte("K"), 64)
	large    = bytes.Repeat([]byte("L"), 16384)
)

func address() string { return fmt.Sprintf("127.0.0.1:%d", *port) }

func serve() error {
	handler := http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path == "/wait" {
			time.Sleep(10 * time.Millisecond)
		}
		w.Header().Set("Content-Type", "application/octet-stream")
		if r.URL.Path == "/large" {
			w.Write(large)
		} else {
			w.Write(small)
		}
	})
	cfg := &tls.Config{MinVersion: tls.VersionTLS13}
	srv := &http3.Server{Addr: address(), Handler: handler, TLSConfig: cfg.Clone()}
	go func() { log.Fatal(srv.ListenAndServeTLS(*cert, *key)) }()
	return (&http.Server{Addr: address(), Handler: handler, TLSConfig: cfg}).ListenAndServeTLS(*cert, *key)
}

// Count TLS records or UDP payload bytes at the client socket, excluding IP/transport headers.
type meter struct{ rx, tx atomic.Int64 }
type tcpMeter struct {
	net.Conn
	*meter
}

func (c tcpMeter) Read(b []byte) (int, error) {
	n, e := c.Conn.Read(b)
	c.rx.Add(int64(n))
	return n, e
}
func (c tcpMeter) Write(b []byte) (int, error) {
	n, e := c.Conn.Write(b)
	c.tx.Add(int64(n))
	return n, e
}

type udpMeter struct {
	net.PacketConn
	*meter
}

func (c udpMeter) ReadFrom(b []byte) (int, net.Addr, error) {
	n, a, e := c.PacketConn.ReadFrom(b)
	c.rx.Add(int64(n))
	return n, a, e
}
func (c udpMeter) WriteTo(b []byte, a net.Addr) (int, error) {
	n, e := c.PacketConn.WriteTo(b, a)
	c.tx.Add(int64(n))
	return n, e
}

func connect(ctx context.Context, cfg *tls.Config, m *meter) (http.RoundTripper, func(), tls.ConnectionState, error) {
	var zero tls.ConnectionState
	if *proto == "h3" {
		udp, e := net.ListenPacket("udp4", "127.0.0.1:0")
		if e != nil {
			return nil, nil, zero, e
		}
		transport := &quic.Transport{Conn: udp}
		if m != nil {
			transport.Conn = udpMeter{udp, m}
		}
		a, e := net.ResolveUDPAddr("udp4", address())
		if e != nil {
			udp.Close()
			return nil, nil, zero, e
		}
		conn, e := transport.Dial(ctx, a, cfg, &quic.Config{Versions: []quic.Version{quic.Version1}})
		closeConn := func() {
			if conn != nil {
				conn.CloseWithError(0, "done")
			}
			transport.Close()
			udp.Close()
		}
		if e != nil {
			closeConn()
			return nil, nil, zero, e
		}
		state := conn.ConnectionState().TLS
		if m != nil {
			return nil, closeConn, state, nil
		}
		return (&http3.Transport{}).NewClientConn(conn), closeConn, state, nil
	}
	raw, e := (&net.Dialer{}).DialContext(ctx, "tcp4", address())
	if e != nil {
		return nil, nil, zero, e
	}
	if m != nil {
		raw = tcpMeter{raw, m}
	}
	c := tls.Client(raw, cfg)
	if e = c.HandshakeContext(ctx); e != nil {
		raw.Close()
		return nil, nil, zero, e
	}
	closeConn := func() { c.Close() }
	if m != nil {
		return nil, closeConn, c.ConnectionState(), nil
	}
	protocols := new(http.Protocols)
	protocols.SetHTTP2(true)
	var used atomic.Bool
	transport := &http.Transport{Protocols: protocols, MaxConnsPerHost: 1,
		DialTLSContext: func(context.Context, string, string) (net.Conn, error) {
			if used.Swap(true) {
				return nil, fmt.Errorf("warm HTTP/2 connection closed")
			}
			return c, nil
		}}
	return transport, func() { transport.CloseIdleConnections(); closeConn() }, c.ConnectionState(), nil
}

type result struct {
	OK, Errors, Timeouts int
	Seconds, P99ms, Rate float64
	P99ShortMs           float64 `json:",omitempty"`
	RX, TX               int64
	FirstError           string
}

func run() (result, error) {
	var out result
	pem, e := os.ReadFile(*cert)
	if e != nil {
		return out, e
	}
	ca := x509.NewCertPool()
	if !ca.AppendCertsFromPEM(pem) {
		return out, fmt.Errorf("invalid CA")
	}
	group := tls.X25519
	if *hybrid {
		group = tls.X25519MLKEM768
	}
	cfg := &tls.Config{RootCAs: ca, ServerName: "localhost", MinVersion: tls.VersionTLS13, NextProtos: []string{*proto}, CurvePreferences: []tls.CurveID{group}}
	ctx, cancel := context.WithTimeout(context.Background(), 4*time.Second)
	defer cancel()
	var m *meter
	if *mode == "handshake" {
		m = &meter{}
	}
	start := time.Now()
	rt, closeConn, state, e := connect(ctx, cfg, m)
	elapsed := time.Since(start)
	if e != nil {
		return out, e
	}
	defer closeConn()
	if state.CipherSuite != tls.TLS_AES_128_GCM_SHA256 || state.Version != tls.VersionTLS13 || state.NegotiatedProtocol != *proto || state.CurveID != group || state.DidResume || len(state.VerifiedChains) == 0 {
		return out, fmt.Errorf("unexpected negotiation")
	}
	if m != nil {
		out.OK = 1
		out.Seconds = elapsed.Seconds()
		out.RX = m.rx.Load()
		out.TX = m.tx.Load()
		return out, nil
	}
	var fixture struct {
		Paths  []string
		Bodies map[string]string
	}
	if *workload != "" {
		data, err := os.ReadFile(*workload)
		if err != nil {
			return out, err
		}
		if err := json.Unmarshal(data, &fixture); err != nil {
			return out, err
		}
		if *mode != "fast" || len(fixture.Paths) == 0 {
			return out, fmt.Errorf("workload requires fast mode and at least one path")
		}
		for _, path := range fixture.Paths {
			_, exists := fixture.Bodies[path]
			if !exists || len(path) == 0 || path[0] != '/' {
				return out, fmt.Errorf("invalid workload path %q", path)
			}
		}
	}
	request := func(path string) error {
		want := small
		if path == "/large" {
			want = large
		}
		if fixture.Bodies != nil {
			want = []byte(fixture.Bodies[path])
		}
		c, done := context.WithTimeout(context.Background(), 3*time.Second)
		defer done()
		req, e := http.NewRequestWithContext(c, "GET", "https://localhost"+path, nil)
		if e != nil {
			return e
		}
		resp, e := rt.RoundTrip(req)
		if e != nil {
			return e
		}
		defer resp.Body.Close()
		got, e := io.ReadAll(io.LimitReader(resp.Body, int64(len(want)+1)))
		if e != nil {
			return e
		}
		if resp.StatusCode != 200 || !bytes.Equal(got, want) {
			return fmt.Errorf("status %d, bytes %d, wanted %d", resp.StatusCode, len(got), len(want))
		}
		return nil
	}
	for i := 0; i < 8; i++ {
		path := "/small"
		if i%2 == 0 {
			path = "/large"
		}
		if len(fixture.Paths) > 0 {
			path = fixture.Paths[i%len(fixture.Paths)]
		}
		if e := request(path); e != nil {
			return out, fmt.Errorf("warmup: %w", e)
		}
	}
	type job struct {
		id        int
		scheduled time.Time
	}
	jobs := make(chan job)
	var wg sync.WaitGroup
	var mu sync.Mutex
	samples := make([]float64, 0, *count)
	var shortSamples []float64
	for w := 0; w < *parallel; w++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for j := range jobs {
				t := j.scheduled
				if t.IsZero() {
					t = time.Now()
				}
				path := "/small"
				if *mode == "mixed" && j.id%10 == 0 {
					path = "/large"
				}
				if *mode == "wait" && j.id%20 == 0 {
					path = "/wait"
				}
				if len(fixture.Paths) > 0 {
					path = fixture.Paths[j.id%len(fixture.Paths)]
				}
				e := request(path)
				latency := float64(time.Since(t)) / float64(time.Millisecond)
				mu.Lock()
				if e == nil {
					out.OK++
					samples = append(samples, latency)
					if *mode == "wait" && path == "/small" {
						shortSamples = append(shortSamples, latency)
					}
				} else {
					out.Errors++
					if n, ok := e.(net.Error); ok && n.Timeout() {
						out.Timeouts++
					}
					if out.FirstError == "" {
						out.FirstError = e.Error()
					}
				}
				mu.Unlock()
			}
		}()
	}
	start = time.Now()
	for i := 0; i < *count; i++ {
		j := job{id: i}
		if *mode == "mixed" || *mode == "wait" {
			j.scheduled = start.Add(time.Duration(i) * time.Second / time.Duration(*rate))
			time.Sleep(time.Until(j.scheduled))
		}
		jobs <- j
	}
	close(jobs)
	wg.Wait()
	out.Seconds = time.Since(start).Seconds()
	out.Rate = float64(out.OK) / out.Seconds
	sort.Float64s(shortSamples)
	if len(shortSamples) > 0 {
		out.P99ShortMs = shortSamples[(99*len(shortSamples)+99)/100-1]
	}
	sort.Float64s(samples)
	if len(samples) > 0 {
		out.P99ms = samples[(99*len(samples)+99)/100-1]
	}
	return out, nil
}
func main() {
	flag.Parse()
	if *mode == "serve" {
		log.Fatal(serve())
	}
	if !slices.Contains([]string{"fast", "mixed", "wait", "handshake"}, *mode) || (*proto != "h3" && *proto != "h2") || *count < 1 || *parallel < 1 || *rate < 1 {
		log.Fatal("invalid configuration")
	}
	out, e := run()
	if e != nil {
		log.Fatal(e)
	}
	if e = json.NewEncoder(os.Stdout).Encode(out); e != nil {
		log.Fatal(e)
	}
}
