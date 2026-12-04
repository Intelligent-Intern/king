<?php
[$script, $port, $cert, $key] = $argv;
$open = static fn () => king_http3_server_open('127.0.0.1', (int)$port, [
    'tls_default_cert_file' => $cert, 'tls_default_key_file' => $key,
]);
$server = $open();
if (!$server || $open() !== false) throw new RuntimeException('UDP bind ownership failed');
stream_set_blocking(STDIN, false);
echo "READY\n";
fflush(STDOUT);
$count = 0;
$handler = static function (array $request) use (&$count, $server): array {
    try {
        king_http3_server_close($server);
        throw new RuntimeException('reentrant close accepted');
    } catch (Error $e) {
        if (!str_contains($e->getMessage(), 'after poll')) throw $e;
    }
    return ['status' => 201, 'headers' => ['x-marker' => $request['headers']['x-marker'] ?? ''],
        'body' => ++$count . ' ' . $request['uri'] . ' ' . $request['body']];
};
while (fgets(STDIN) === false && !feof(STDIN)) {
    if (!king_http3_server_poll($server, $handler, 25)) throw new RuntimeException(king_get_last_error());
}
king_http3_server_close($server);
$again = $open();
if (!$again) throw new RuntimeException('port still in use');
king_http3_server_close($again);
echo "CLOSED $count\n";
