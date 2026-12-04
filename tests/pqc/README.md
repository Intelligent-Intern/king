# Pinned BoringSSL PQC investigation

The LSQUIC lock names BoringSSL `0.20260413.0` and object `e1acfa3193d44166ce77df74c5285afea983fc63`. This object is an annotated tag. It resolves to commit `78f7fbeec98a2fb15acea6f7a9f1def7f2e6d9a0`. The tested cached headers match the checked-out tag byte for byte. The static libraries were taken from King's existing LSQUIC build cache.

The native tests exercise BoringSSL directly. They do not exercise a King network endpoint or establish a King PQC security policy. Both endpoints in the TLS harness share an in-memory BIO pair. The server certificate is ephemeral. Tests assert the negotiated group and reject a classical-only client when the server allows only the hybrid group. The crypto test checks round trips for ML-KEM-768, ML-KEM-1024, X-Wing and ML-DSA-65, incorrect ciphertext lengths for ML-KEM and a modified signature for ML-DSA. A matching pair of encapsulation secrets does not authenticate a peer.

```sh
export BORINGSSL_INCLUDE="$PWD/.cache/king/lsquic/src/boringssl/include"
export BORINGSSL_LIB="$PWD/.cache/king/lsquic/runtime/prefix/boringssl/lib"
export PQC_TEST_TMP="$PWD/var/pqc-test"
tests/pqc/check-boringssl.sh
taskset -c 8 tests/pqc/check-boringssl.sh benchmark > "$PQC_TEST_TMP/tls-benchmark.csv"
```

Run from a King checkout with the pinned LSQUIC dependencies already bootstrapped. The benchmark emits 100 classical and 100 hybrid individual handshakes in alternating order, including context creation and certificate loading. `max_rss_kb` is the process high-water mark, not per-handshake allocation. The byte counts are TLS records written by each peer during the handshake. This in-process microbenchmark has no QUIC, network traffic, independent peers, HTTP workload, ticket resumption, or 0-RTT. It is not a King throughput benchmark.

The pinned implementation's `ssl/ssl_key_share.cc` defaults to X25519, P-256, and P-384. X25519MLKEM768 must be explicitly configured. King configures the native server groups explicitly on both UDP and TCP. See [native web server policy](../../docs/pqc.md#native-web-server-policy).

The pinned headers expose ML-KEM-768 and -1024, ML-DSA, and X-Wing APIs. King exposes these as application primitives as described below, independently of TLS. TLS hybrid key agreement does not make certificate signatures post-quantum.

On an i9-13900HX pinned to CPU 8 on 2026-12-03, the alternating 100-sample run produced median / p95 / p99 latencies of 0.209 / 0.232 / 0.257 ms for classical and 0.312 / 0.332 / 0.352 ms for hybrid. The generated ephemeral ECDSA certificate and exact TLS handshake record bytes affect these results. The TLS bytes written by the classical client/server were 243/675, versus 1463/1763 with hybrid. This is only the test process and the BoringSSL library, with both endpoints on the same core. The sample does not include app-level King, QUIC, real network latency, or a separately measured memory footprint for each mode.

The `king_pqc_xwing_*` procedural API is available only in the BoringSSL/LSQUIC build. The availability function returns false on other builds and cryptographic operations raise an exception. Keys, ciphertext and shared secrets are binary strings. Callers must store private keys and shared secrets securely and avoid logging them. PHP strings can be copied by the runtime and cannot be guaranteed to be erased after use. X-Wing is a KEM and does not provide authenticated encryption or authenticate the peer; derive application keys using a domain-separated KDF and use a suitable authenticated protocol. BoringSSL's X-Wing implementation follows draft-connolly-cfrg-xwing-kem-06, so wire compatibility must be versioned.

For an independent implementation check, `xwing-interop.php` accepts the Composer autoloader of ParagonIE `pqcrypto_compat` as an explicit test-only argument. A five-round test in each direction passed against commit `d15b17cc6f2e922c780e928d27f4677aba0b8e05`, using its pure-PHP implementation and a temporary Composer installation. This test dependency is not part of King or its runtime. Corrupted, correctly sized KEM ciphertexts may produce an unrelated secret through implicit rejection, so callers must verify authenticity with an authenticated protocol; successful decapsulation alone does not establish ciphertext validity.

`king_pqc_mlkem_keypair()`, `king_pqc_mlkem_encapsulate()` and `king_pqc_mlkem_decapsulate()` accept the explicit security level 768 or 1024. The returned private seed is the 64-byte `d || z` seed representation. `king_pqc_mldsa_keypair()`, `king_pqc_mldsa_sign()` and `king_pqc_mldsa_verify()` support levels 44, 65 and 87 and a binary context of at most 255 bytes. Their private seed is 32 bytes. Keep seeds and derived secrets confidential, and use authenticated protocols around KEMs. PHP may retain copies of secret strings.

`mlkem-interop.php` and `mldsa-interop.php` accept the same independent ParagonIE autoloader as `xwing-interop.php`. Each was tested in both directions for every supported level against the same pinned test checkout, including five rounds with explicit signature contexts. Invalid signatures return false and malformed input lengths are rejected. The independent implementation is used only in tests.

## Native King server wire test

Build the independent client with Go 1.27 or later. Go and quic-go are test tools only. Use King's full LSQUIC/BoringSSL build with both native TCP parsers, PHP CLI, OpenSSL CLI and Python 3. From the repository root:

```sh
export KING_TEST_PQC_PEER="$(mktemp -d)/server-pqc-peer"
(cd tests/pqc/transport-peer && go build -mod=readonly -o "$KING_TEST_PQC_PEER" .)
export KING_LSQUIC_LIBRARY="$PWD/.cache/king/lsquic/runtime/prefix/lib/liblsquic.so"
python3 -B extension/tests/server_pqc_policy_peer.py "$(command -v php)"
```

Set `KING_TEST_SERVER_MODULE` for alternative module locations. The driver creates a temporary certificate, PHP configuration, handler and invocation log and uses loopback sockets. It compares ALPN and the actual TLS group at the independent client with the protocol returned by the PHP handler. It also checks rejected connections leave the handler log untouched. The same driver runs under PHPT 813. PHPTs 814 and 815 cover configuration and unsupported listener paths. Run 816 on a build configured without LSQUIC.

The [single-core service benchmark](../server-bench/README.md) measures negotiated classical and hybrid TLS on HTTP/2 and HTTP/3 with an independent client.
