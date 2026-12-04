// Independent TLS/QUIC peer for the native King server policy matrix.
package main

import (
	"context"
	"crypto/tls"
	"crypto/x509"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"os"
	"sync"
	"time"

	quic "github.com/quic-go/quic-go"
	"github.com/quic-go/quic-go/http3"
)

type result struct {
	ALPN    string
	Group   uint16
	Auth    string
	Body    string
	Resumed bool
	Early   bool
}

// QUIC can deliver a session ticket after the response. Keep the first
// connection alive until its ticket arrives before testing reconnection.
type ticketCache struct {
	tls.ClientSessionCache
	received chan struct{}
	once     sync.Once
}

func (c *ticketCache) Put(key string, state *tls.ClientSessionState) {
	c.ClientSessionCache.Put(key, state)
	if state != nil {
		c.once.Do(func() { close(c.received) })
	}
}

func request(addr, proto string, config *tls.Config, waitForTicket <-chan struct{}) (result, error) {
	ctx, cancel := context.WithTimeout(context.Background(), 4*time.Second)
	defer cancel()
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, "https://"+addr+"/check", nil)
	if err != nil {
		return result{}, err
	}
	req.Host = "localhost"
	var response *http.Response
	var early bool
	if proto == "h3" {
		version := quic.Version1
		if os.Getenv("KING_TEST_QUIC_VERSION") == "2" {
			version = quic.Version2
		}
		conn, err := quic.DialAddrEarly(ctx, addr, config, &quic.Config{Versions: []quic.Version{version}})
		if err != nil {
			return result{}, err
		}
		defer conn.CloseWithError(0, "done")
		transport := &http3.Transport{}
		req.Method = http3.MethodGet0RTT
		response, err = transport.NewClientConn(conn).RoundTrip(req)
		if err != nil {
			return result{}, err
		}
		early = conn.ConnectionState().Used0RTT
	} else {
		protocols := new(http.Protocols)
		protocols.SetHTTP1(proto == "http/1.1")
		protocols.SetHTTP2(proto == "h2")
		transport := &http.Transport{TLSClientConfig: config, Protocols: protocols}
		defer transport.CloseIdleConnections()
		response, err = transport.RoundTrip(req)
		if err != nil {
			return result{}, err
		}
	}
	defer response.Body.Close()
	body, err := io.ReadAll(response.Body)
	if err != nil {
		return result{}, err
	}
	state := response.TLS
	if response.StatusCode != 200 || state == nil || len(state.VerifiedChains) == 0 || state.Version != tls.VersionTLS13 {
		return result{}, fmt.Errorf("response status %d; TLS state present: %t", response.StatusCode, state != nil)
	}
	if waitForTicket != nil {
		select {
		case <-waitForTicket:
		case <-ctx.Done():
			return result{}, fmt.Errorf("no resumption ticket received: %w", ctx.Err())
		}
	}
	return result{state.NegotiatedProtocol, uint16(state.CurveID), state.PeerCertificates[0].PublicKeyAlgorithm.String(), string(body), state.DidResume, early}, nil
}

func run() error {
	if len(os.Args) != 6 {
		return fmt.Errorf("usage: peer address ca.pem protocol groups tickets|fresh")
	}
	addr, path, proto, offer := os.Args[1], os.Args[2], os.Args[3], os.Args[4]
	groups := map[string][]tls.CurveID{"classic": {tls.X25519}, "hybrid": {tls.X25519MLKEM768}, "both": {tls.X25519, tls.X25519MLKEM768}}
	pem, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	roots := x509.NewCertPool()
	if !roots.AppendCertsFromPEM(pem) || len(groups[offer]) == 0 {
		return fmt.Errorf("invalid CA or group offer")
	}
	cache := &ticketCache{ClientSessionCache: tls.NewLRUClientSessionCache(4), received: make(chan struct{})}
	config := &tls.Config{ServerName: "localhost", RootCAs: roots, MinVersion: tls.VersionTLS13, NextProtos: []string{proto}, CurvePreferences: groups[offer], ClientSessionCache: cache}
	for i := 0; i < 2; i++ {
		var ticket <-chan struct{}
		if i == 0 && os.Args[5] == "tickets" {
			ticket = cache.received
		}
		r, err := request(addr, proto, config, ticket)
		if err != nil {
			return err
		}
		if os.Args[5] == "fresh" {
			select {
			case <-cache.received:
				return fmt.Errorf("required listener issued a resumption ticket")
			default:
			}
		}
		if err = json.NewEncoder(os.Stdout).Encode(r); err != nil {
			return err
		}
	}
	return nil
}

func main() {
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
