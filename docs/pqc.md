# Application-level post-quantum primitives

King exposes application-level X-Wing, ML-KEM-768/1024, and ML-DSA-44/65/87 when compiled against the pinned BoringSSL backend. `king_pqc_capabilities()` reports whether the primitives are available. When the provider is unavailable, cryptographic operations raise `RuntimeException`; they never substitute a different implementation.

The X-Wing API is `king_pqc_xwing_keypair()`, `king_pqc_xwing_encapsulate($publicKey)`, and `king_pqc_xwing_decapsulate($privateKey, $ciphertext)`. Keys and ciphertext are binary strings. Key generation returns `public_key` and `private_key`; encapsulation returns `ciphertext` and `shared_secret`.

For ML-KEM, use `king_pqc_mlkem_keypair($level)`, `king_pqc_mlkem_encapsulate($level, $publicKey)` and `king_pqc_mlkem_decapsulate($level, $privateSeed, $ciphertext)`. The level must be 768 or 1024. The private key value is the 64-byte `d || z` seed representation. BoringSSL regenerates the expanded private key from this seed for each decapsulation.

For ML-DSA, use `king_pqc_mldsa_keypair($level)`, `king_pqc_mldsa_sign($level, $privateSeed, $message, $context = '')`, and `king_pqc_mldsa_verify($level, $publicKey, $message, $signature, $context = '')`. Levels 44, 65 and 87 are supported. The private seed is 32 bytes. Contexts are binary strings limited to 255 bytes and must match at signing and verification. Verification returns `false` for an invalid signature. Bad key sizes, contexts, and unsupported levels raise `ValueError`.

All key material and outputs are raw binary, not printable text. Protect private seeds and shared secrets, never put them into logs, and use an authenticated protocol and an appropriate domain-separated key derivation function. Both KEMs use implicit rejection: a correctly sized invalid ciphertext may return an unrelated secret instead of an error. A successful decapsulation therefore does not authenticate the ciphertext or peer. Private inputs are marked `SensitiveParameter` in stack traces on PHP 8.2 and later. Native temporary private-key structures are cleared after use. PHP may copy or retain binary strings; their complete erasure from process memory cannot be guaranteed.

The pinned X-Wing provider implements draft-connolly-cfrg-xwing-kem-06. Version or negotiate the wire format with peers. The pinned BoringSSL version, supported algorithms, TLS handshake investigation and independent interoperability test instructions are described in `tests/pqc/README.md`.

These application-level primitives do not change TLS, QUIC or certificate authentication. In particular, availability of X-Wing or ML-KEM does not establish that a connection negotiated post-quantum key exchange, and a hybrid key exchange does not make certificate signatures post-quantum.

## Native web server policy

Set `king.tls_server_pqc_policy` in php.ini. Where configuration overrides are enabled, `King\Config` accepts the key `tls.server_pqc_policy`. A system value of `required` also applies to per-listener configuration. Restart the listener to apply a new policy. The direct HTTP/3 listener and the optional native HTTP/2 and HTTP/1.1 TCP listeners configure TLS 1.3 through the same provider code.

| Policy | Permitted key exchange on the pinned BoringSSL build | Repeat connections |
| --- | --- | --- |
| `disabled` | Classical groups from `king.tls_curves` | Resumption permitted |
| `preferred` (default) | Prefer X25519MLKEM768, allow configured classical groups | Resumption permitted |
| `required` | Only X25519MLKEM768 (0x11ec) | Fresh handshake, ticket issuance and resumption disabled |

The default classical list is `P-256:X25519`. The two policies that permit classical exchange validate that list before reporting readiness. Early application data is disabled in all three modes, including when the general early-data option is enabled. The native QUIC listener advertises IETF QUIC v1 and v2. A build without the hybrid group rejects `required`; a build without LSQUIC cannot start the native web service. Legacy King HTTP listener helpers using cleartext or an in-process session reject `required` before dispatch.

The policy covers inbound connections to these listeners. Outbound clients, administrative listeners and application-level messages use their respective transport configurations. Certificate authentication continues to use the configured certificate and provider signature algorithms. The integration test negotiates hybrid exchange with an ordinary ECDSA certificate.
