<?php
[, $port, $cert, $key] = $argv;
$listener = king_http3_server_open('127.0.0.1', (int)$port, [
    'tls_default_cert_file' => $cert, 'tls_default_key_file' => $key,
]);
if (!$listener) throw new RuntimeException(king_get_last_error());
$dir = getenv('KING_TEST_POOL_DIR');
if (king_http3_server_start_workers($listener, $dir . '/bad.php', 1)) {
    throw new RuntimeException('failed bootstrap accepted');
}
if (!king_http3_server_start_workers($listener, __DIR__ . '/http3_pool_handler.inc')) {
    throw new RuntimeException(king_get_last_error());
}
try {
    echo "READY\n";
    fflush(STDOUT);
    stream_set_blocking(STDIN, false);
    while (fgets(STDIN) === false && !feof(STDIN)) {
        if (!king_http3_server_poll($listener, null, 25)) throw new RuntimeException(king_get_last_error());
    }
} finally {
    king_http3_server_close($listener);
}
if (pcntl_waitpid(-1, $status, WNOHANG) !== -1 || pcntl_get_last_error() !== PCNTL_ECHILD) {
    throw new RuntimeException('unreaped worker after listener close');
}
