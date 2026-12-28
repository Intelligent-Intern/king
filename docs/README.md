# King Primitives

[Start an HTTPS server](../README.md#run-the-demo) · [Build King](runtime-guide.md#build) ·
[Listener architecture](http3-server-architecture.md) · [Adaptive polling](listener-polling.md) ·
[Benchmarks](server-performance.md)

The guides below cover procedural and object-oriented PHP APIs. Where a guide
uses a userland adapter, it identifies the native functions underneath it.

## Table of Contents

- [Source Layout](source-layout.md)
- [Async and Awaitables](async-awaitables.md)
- [Config, Session, TLS, and QUIC](config-session-tls-quic.md)
- [HTTP/1](http1.md)
- [HTTP/2](http2.md)
- [HTTP/3](http3.md)
- [Single-core web server measurements](server-performance.md)
- [Chirper application benchmark](chirper-benchmark.md)
- [WebSocket](websocket.md)
- [Pipeline Orchestrator](pipeline-orchestrator.md)
- [XSLT 2.0/3.0 for E-Invoicing](xslt.md)
- [MCP](mcp.md)
- [Post-quantum application primitives](pqc.md)
- [IIBIN](iibin.md)
- [Object Store](object-store.md)
- [CDN](cdn.md)
- [Semantic DNS](semantic-dns.md)
- [Autoscaling](autoscaling.md)
- [Telemetry](telemetry.md)
- [System Runtime](system-runtime.md)
- [RTP](rtp.md)
- [DB Ingest](db-ingest.md)
- [Local Quantized Inference](inference.md)
- [Fine-Tuning Preparation](fine-tuning.md)
- [GPU Readiness Runbook](gpu-readiness.md)
- [OpenAI-Compatible Inference Router](openai-compatible-inference.md)
- [E-Invoicing, EDI, and B2B Commerce Platform](e-invoicing-commerce-platform.md)
- [E-Invoicing, EDI, and B2B Commerce Platform: OO Implementation](e-invoicing-commerce-platform-oo.md)

## Ground Rules

- Procedural APIs use the `king_*` naming scheme.
- Native OO APIs live under `King\...`, `King\Client\...`, or
  `King\WebSocket\...`.
- Async methods return `King\Awaitable` and are resolved with `king_await()`
  or `$awaitable->await()`.
- Errors should be handled through exceptions. `king_get_last_error()` exists
  for older integration points.
- Configuration flows through either `King\Config` or, for older functions,
  an array or `king_new_config()`.
