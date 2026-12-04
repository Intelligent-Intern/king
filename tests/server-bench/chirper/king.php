<?php
$port = (int) $argv[1];
require __DIR__.'/chirps.php';
$db = new PDO('mysql:host=127.0.0.1;port=41833;dbname=chirper;charset=utf8mb4','bench','bench-local-test',
              [PDO::ATTR_DEFAULT_FETCH_MODE=>PDO::FETCH_ASSOC, PDO::ATTR_ERRMODE=>PDO::ERRMODE_EXCEPTION]);
$handler = static function (array $request) use ($db, $port): array {
    $path = $request['uri'] ?? '';
    return match ($path) {
        '/up' => ['status' => 200, 'body' => ''],
        '/json' => ['status' => 200, 'headers' => ['Content-Type' => 'application/json'],
                    'body' => json_encode(['message' => 'Hallo King', 'id' => 42], JSON_THROW_ON_ERROR)],
        default => chirps($db,$path,$port),
    };
};
while (true) {
    $ok = king_http1_server_listen_once('127.0.0.1', $port, ['tcp.persistent_listener' => true], $handler);
    if ($ok) continue;
    $error = king_get_last_error();
    if (!str_contains($error, 'timed out while waiting for the HTTP/1 accept phase')
        && !str_contains($error, 'before a complete HTTP/1 request head was received')
        && !str_contains($error, 'write')) {
        fwrite(STDERR, king_get_last_error() . PHP_EOL);
        exit(1);
    }
}
