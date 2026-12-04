# Cross-node bucket notifications

Use `BucketWatch` for HTTP uploads and authorized WebSocket subscriptions on separate King nodes. The adapter uses the existing native object store and WebSocket API. PostgreSQL orders events per tenant and bucket. A notification contains no document metadata; it wakes a worker which reads the committed rows for its authorized scope.

## Wiring

Apply `schema.sql` once to an application database using a migration role. Give the service role SELECT, INSERT and UPDATE on the heads table and SELECT and INSERT on the events table. Restrict database access to trusted services. Use verified TLS for remote database connections. Configure libpq through a service file or the application's secret store.

In the handler bootstrap, initialize `King\ObjectStore` with the local_fs backend and a pre-provisioned storage root. If other nodes must read the objects, mount the same durable filesystem on those nodes with working file and directory fsync and locking. Each upload returns an immutable storage key. The original filename is metadata.

```php
use King\Realtime\BucketWatch;

require_once __DIR__ . '/userland/bucket-watch/BucketWatch.php';
// $resolveTenant is the application's authorization callable.
return new BucketWatch(
    $resolveTenant,
    static fn() => pg_connect('service=king_events connect_timeout=2', PGSQL_CONNECT_FORCE_NEW)
);
```

The callable takes the request, permission (`upload` or `watch`) and bucket. It must authenticate the caller, enforce the bucket permission and return its trusted tenant identifier or null. For browser cookie authentication, include the application's origin and CSRF checks. Permission is checked before connecting to the journal. An existing subscription rechecks on each batch and at least once per ten-second idle wait while the services are responsive.

* Serve `POST /upload?bucket=inbox&object=invoice.pdf` from the worker bootstrap of `bin/king-webserver`. Send an `Idempotency-Key` header containing a UUID. A retry of the same bytes and name returns the same receipt. Reusing the ID for different input returns 409. The body limit is 1 MiB.
* Serve `GET /watch?bucket=inbox` with the same handler on King's existing HTTP/1.1 WebSocket-upgrade listener. Run subscriptions in dedicated, supervised worker processes. Each active watch occupies one process and one PostgreSQL connection. Use a bounded pool and size database connections accordingly. The existing HTTP/1.1 upgrade listener is plaintext. Keep it on loopback or inside an authenticated encrypted transport. The native TLS TCP fallback currently handles ordinary HTTP requests only.
* A fresh subscription gets a `subscribed` message with the current cursor. Each `object.available` message includes its cursor, event ID, original filename, storage key and byte size. Store the cursor **after** applying the event. Reconnect with `/watch?bucket=inbox&after=42`. Cursors are decimal strings scoped to the authorized tenant and bucket. A cursor beyond the current head returns 409. A client that crashes between applying a message and saving its cursor can see it again; use its scoped event ID to deduplicate.

## Failure and storage semantics

The writer holds the bucket head row lock through commit. This ensures event sequence and commit order agree across writers. A successful native `ObjectStore::put(..., ['sync_local_write' => true])` flushes the payload, metadata and containing directory before the worker inserts the event. PostgreSQL commits the journal row and notification together. The adapter issues the receipt after that commit.

An interrupted write can leave an unreferenced object between the filesystem write and the database commit. Retrying the same operation reuses its storage key. Reconcile orphans offline against `king_bucket_events.storage_key` while writes are stopped. Back up the journal and storage together. The journal retains events for replay and idempotency; its size grows with committed uploads. Pruning requires an explicit replay horizon and a cursor-resynchronization design.

A database lock waits at most 500 ms per statement; each SQL statement has a two-second server-side timeout. A blocked worker or slow subscriber never performs broker I/O on the native network loop. Reads are limited to 32 journal entries per batch. If the broker is unavailable, an upload returns 503 and can be retried with the same key. On a lost watch connection, reconnect with the last applied cursor.

## Reproduce the integration test

Build King with LSQUIC and native HTTP/1.1 support. Provide PHP CLI with ext-pgsql, OpenSSL CLI, Docker, psql, and a Python interpreter with aioquic 1.3.0 and websockets 15.0.1. From the repository root:

```sh
export KING_LSQUIC_LIBRARY=/absolute/path/to/liblsquic.so
export KING_TEST_AIOQUIC_PYTHON=/absolute/path/to/test-venv/bin/python
tests/realtime/test-bucket-watch.sh
```

The test creates a disposable PostgreSQL 16 container bound to loopback and two independent King services. It checks rejected subscriptions, tenant and bucket separation, simultaneous duplicate writes, conflicting retries, failed payload and metadata writes, replay across a watch-node restart, live delivery after reconnect, and QUIC progress while both upload workers are blocked on the broker.
