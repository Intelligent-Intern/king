<?php
declare(strict_types=1);

namespace King\Realtime;

use Closure;
use King\ObjectStore;
use PgSql\Connection;
use RuntimeException;
use Throwable;

/**
 * HTTP upload worker and dedicated WebSocket worker share this handler.
 * resolveTenant(request, permission, bucket) returns the authorized tenant ID
 * or null. connect() returns a dedicated ext-pgsql connection in autocommit.
 */
final class BucketWatch
{
    public function __construct(private Closure $resolveTenant, private Closure $connect) {}

    public function __invoke(array $request): array
    {
        $path = parse_url($request['uri'], PHP_URL_PATH);
        $method = $request['method'];
        if (!(($path === '/upload' && $method === 'POST') || ($path === '/watch' && $method === 'GET'))) {
            return ['status' => 404];
        }
        parse_str((string)parse_url($request['uri'], PHP_URL_QUERY), $params);
        $bucket = $params['bucket'] ?? null;
        if (!is_string($bucket) || !preg_match('/\A[a-zA-Z0-9_-]{1,80}\z/', $bucket)) {
            return ['status' => 400];
        }
        $permission = $path === '/watch' ? 'watch' : 'upload';
        $tenant = ($this->resolveTenant)($request, $permission, $bucket);
        if (!is_string($tenant) || $tenant === '') return ['status' => 403];
        $scope = hash('sha256', json_encode([$tenant, $bucket], JSON_THROW_ON_ERROR));

        try {
            $db = ($this->connect)();
            if (!$db instanceof Connection) throw new RuntimeException('Journal unavailable');
            $this->query($db, "SET statement_timeout = '2s'");
            $this->query($db, "SET lock_timeout = '500ms'");
            if ($permission === 'upload') return $this->upload($db, $request, $params, $scope);
            return $this->watch($db, $request, $params, $scope, $tenant);
        } catch (Throwable $e) {
            // The caller can safely retry an upload using the same operation ID.
            return ['status' => 503, 'headers' => ['retry-after' => '1'], 'body' => 'Bucket service unavailable'];
        } finally {
            if (isset($db) && $db instanceof Connection) pg_close($db);
        }
    }

    private function query(Connection $db, string $sql, array $parameters = []): \PgSql\Result
    {
        $result = @pg_query_params($db, $sql, $parameters);
        if ($result === false) throw new RuntimeException('Bucket journal query failed');
        return $result;
    }

    private function upload(Connection $db, array $request, array $params, string $scope): array
    {
        $operation = $request['headers']['idempotency-key'] ?? null;
        $name = $params['object'] ?? null;
        if (!is_string($operation) || !preg_match('/\A[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}\z/i', $operation)
            || !is_string($name) || !preg_match('/\A[^\p{C}\/\\\\]{1,127}\z/u', $name)) return ['status' => 400];
        $data = $request['body'];
        if (strlen($data) > 1048576) return ['status' => 413];
        $digest = hash('sha256', $data);
        $key = hash('sha256', $scope . strtolower($operation) . $digest);
        $this->query($db, 'BEGIN');
        $this->query($db, 'SET LOCAL synchronous_commit = on');
        $this->query($db, 'INSERT INTO king_bucket_heads VALUES ($1,0) ON CONFLICT DO NOTHING', [$scope]);
        // Sequence allocation is serialized until commit, including concurrent
        // writers. A reader can never advance past a still-uncommitted event.
        $this->query($db, 'SELECT seq FROM king_bucket_heads WHERE scope=$1 FOR UPDATE', [$scope]);
        $old = pg_fetch_assoc($this->query($db,
            'SELECT * FROM king_bucket_events WHERE scope=$1 AND operation=$2', [$scope, $operation]));
        if ($old) {
            $this->query($db, 'ROLLBACK');
            if ($old['digest'] !== $digest || $old['object_name'] !== $name) return ['status' => 409];
            return $this->receipt($old);
        }

        if (!ObjectStore::put($key, $data, ['sync_local_write' => true])) {
            throw new RuntimeException('Object storage write failed');
        }
        $seq = pg_fetch_result($this->query($db,
            'UPDATE king_bucket_heads SET seq=seq+1 WHERE scope=$1 RETURNING seq', [$scope]), 0, 0);
        $row = pg_fetch_assoc($this->query($db,
            'INSERT INTO king_bucket_events (scope,seq,operation,object_name,digest,size_bytes,storage_key)
             VALUES ($1,$2,$3,$4,$5,$6,$7) RETURNING *',
            [$scope,$seq,$operation,$name,$digest,strlen($data),$key]));
        $this->query($db, "SELECT pg_notify($1,'')", [$this->channel($scope)]);
        $this->query($db, 'COMMIT');
        return $this->receipt($row);
    }

    private function receipt(array $row): array
    {
        return ['status' => 200, 'headers' => ['content-type' => 'application/json'],
            'body' => json_encode(['cursor' => $row['seq'], 'storage_key' => $row['storage_key']], JSON_THROW_ON_ERROR)];
    }

    private function channel(string $scope): string
    {
        // PostgreSQL identifiers are limited to 63 bytes. Queries still filter
        // by the entire scope; channel notifications carry no object data.
        return 'king_b_' . substr($scope, 0, 56);
    }

    private function watch(Connection $db, array $request, array $params, string $scope, string $tenant): array
    {
        $after = $params['after'] ?? null;
        if ($after !== null && (!is_string($after) || !preg_match('/\A[0-9]+\z/', $after) ||
            filter_var($after, FILTER_VALIDATE_INT) === false)) return ['status' => 400];
        if (!isset($request['session'], $request['stream_id'])) return ['status' => 426];
        $this->query($db, 'LISTEN ' . $this->channel($scope));
        $head = (int)pg_fetch_result($this->query($db,
            'SELECT COALESCE((SELECT seq FROM king_bucket_heads WHERE scope=$1),0)', [$scope]), 0, 0);
        $cursor = $after === null ? $head : (int)$after;
        if ($cursor > $head) return ['status' => 409];

        $ws = king_server_upgrade_to_websocket($request['session'], $request['stream_id']);
        if (!$ws) return ['status' => 426];
        try {
            $this->send($ws, ['event' => 'subscribed', 'bucket' => $params['bucket'], 'cursor' => (string)$cursor]);
            $socket = pg_socket($db);
            while (($this->resolveTenant)($request, 'watch', $params['bucket']) === $tenant) {
                $rows = $this->query($db,
                    'SELECT seq, operation, object_name, size_bytes, storage_key FROM king_bucket_events
                     WHERE scope=$1 AND seq>$2 ORDER BY seq LIMIT 32', [$scope,$cursor]);
                while ($row = pg_fetch_assoc($rows)) {
                    $this->send($ws, ['event' => 'object.available', 'bucket' => $params['bucket'],
                        'cursor' => $row['seq'], 'event_id' => $row['operation'], 'object_id' => $row['object_name'],
                        'storage_key' => $row['storage_key'], 'size' => (int)$row['size_bytes']]);
                    $cursor = (int)$row['seq'];
                }
                if (pg_num_rows($rows) === 32) continue;
                // A notification may already have arrived during the SELECT.
                if (pg_get_notify($db) !== false) continue;
                $read = [$socket];
                $write = $except = null;
                $ready = stream_select($read, $write, $except, 10);
                if ($ready === false || !pg_consume_input($db)) break;
                if (!$ready && !king_client_websocket_ping($ws, '')) break;
                // Process inbound close, ping and pong on the native connection.
                if (king_client_websocket_receive($ws, 0) === false) break;
            }
        } catch (Throwable $e) {
            // The HTTP upgrade has already happened. The peer reconnects with
            // the cursor of its last applied message.
        } finally {
            king_client_websocket_close($ws, 1001, 'Reconnect with last cursor');
        }
        return ['status' => 101];
    }

    private function send(mixed $ws, array $event): void
    {
        if (!king_websocket_send($ws, json_encode($event, JSON_THROW_ON_ERROR))) {
            throw new RuntimeException('WebSocket disconnected');
        }
    }
}
