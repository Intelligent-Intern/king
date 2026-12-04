# PQC implementation status

The feature branch implements application primitives and inbound native web server policy. The branch also includes native server telemetry and an optional cross-node notification adapter. Linux end-to-end testing and the single-core service benchmarks are recorded in the [qualification report](server-performance.md).

## Provider and implemented primitives

The BoringSSL object named in `infra/scripts/lsquic-bootstrap.lock`, `e1acfa3193d44166ce77df74c5285afea983fc63`, is an annotated tag object. It resolves to commit `78f7fbeec98a2fb15acea6f7a9f1def7f2e6d9a0`. The pinned provider exposes X25519MLKEM768, ML-KEM-768/1024, ML-DSA-44/65/87 and the X-Wing draft KEM. The default TLS groups in this version do not include X25519MLKEM768.

The PHP APIs in `pqc.md` wrap the provider's ML-KEM, ML-DSA and X-Wing implementations. They do not implement new cryptographic algorithms. The build profile now selects BoringSSL headers from the installed LSQUIC runtime prefix and rejects a conflicting header override, instead of accidentally compiling against system OpenSSL headers and linking BoringSSL libraries.

The BoringSSL build passed the native PHPT tests for the three primitives, a pinned X-Wing known-answer vector, and existing core and HTTP/3 tests. Independent bidirectional interoperability checks passed for all supported levels against the test-only ParagonIE implementation. The OpenSSL-only build reports the primitives unavailable and rejects operations. A container smoke test loaded the built module and exercised all three primitives; it is not a full reproducible Docker build or a multi-architecture validation.

## Transport audit and remaining work

* The one-shot and persistent HTTP/3 servers and the optional native TCP fallback listeners share TLS policy setup. The pinned provider explicitly enables X25519MLKEM768 in preferred and required modes. See [configuration and scope](pqc.md#native-web-server-policy).
* The independent wire test runs 36 combinations of H3 (QUIC v1 and v2), H2 and H1, three server policies and three client group offers. Eight incompatible combinations fail before PHP dispatch. For each of the 28 compatible combinations the peer authenticates the certificate, checks the negotiated group and completes two application requests on separate connections with a shared client ticket cache. It verifies resumption in permitted modes, fresh key exchange in required mode and absence of accepted early data. The peer offers early requests on QUIC where possible. Startup checks cover invalid policy, an attempted system-policy downgrade and a hybrid group supplied in classical-only configuration.
* The HTTP/3 client uses LSQUIC's client TLS context. HTTP/2 and storage clients use libcurl. Administrative TLS, WebSocket and MCP also have PHP-stream paths. These do not inherit inbound web server policy. Cluster/control-plane, semantic DNS, IIBIN, object storage, MCP and internal agents need their own transport-specific review.
* The pinned provider reports completed key exchange groups by policy and transport, classical fallback, full and resumed handshakes, fatal TLS alerts during handshakes and the actual outgoing CertificateVerify algorithm. The wire matrix checks these counts against peer observations. See [server metrics](telemetry.md#native-web-server-metrics).
* The Linux server matrix exercises IETF QUIC v1 and v2. Fresh Chromium profiles passed on HTTP/3, HTTP/2 and HTTP/1.1. The native suite includes worker termination, cancelled streams and repeated use past the original stream limit. Other browsers, operating systems and architectures need separate qualification.

## Benchmark limitations

`tests/pqc/check-boringssl.sh` performs a 100-sample-per-configuration in-process TLS handshake experiment using the provider directly. It measures neither King request throughput nor QUIC, independent peers, or real network behaviour. The separate [service benchmark](server-performance.md) records 100 randomized samples per configuration with an independent client, real sockets, verified groups and certificate authentication, CPU, RSS, handshake size and tail latency. See `tests/pqc/README.md` for the experiment and its limitations.

CVE and dependency scanning have not been performed; the task explicitly defers them until the Docker implementation is complete.
