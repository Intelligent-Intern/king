<?php
declare(strict_types=1);

require_once __DIR__ . '/../../userland/bucket-watch/BucketWatch.php';
if (!King\ObjectStore::init(['primary_backend' => 'local_fs',
    'storage_root_path' => getenv('KING_TEST_STORE'), 'max_storage_size_bytes' => 4096])) {
    throw new RuntimeException('Unable to open test store');
}
return new King\Realtime\BucketWatch(
    static function (array $request, string $access, string $bucket): ?string {
        if (!in_array($bucket, ['inbox', 'archive'], true)) return null;
        return match ($request['headers']['authorization'] ?? null) {
            'Bearer ' . getenv('KING_TEST_ALPHA') => 'alpha',
            'Bearer ' . getenv('KING_TEST_BETA') => 'beta',
            default => null,
        };
    },
    static fn() => pg_connect('connect_timeout=2', PGSQL_CONNECT_FORCE_NEW)
);
