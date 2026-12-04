<?php
$handler = require __DIR__ . '/bucket-handler.php';
fwrite(STDOUT, "READY\n");
if (!king_http1_server_listen_once('127.0.0.1', (int)$argv[1], null, $handler)) {
    fwrite(STDERR, king_get_last_error() . "\n");
    exit(1);
}
