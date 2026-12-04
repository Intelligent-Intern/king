--TEST--
A short broadcast write resumes at its byte offset and isolates a stalled recipient
--SKIPIF--
<?php
if (PHP_OS_FAMILY !== 'Linux' || !shell_exec('command -v cc')) die('skip requires Linux and cc');
?>
--FILE--
<?php
require __DIR__ . '/server_websocket_wire_helper.inc';
$lib = tempnam(sys_get_temp_dir(), 'king-ws-fault-');
try {
    exec('cc -shared -fPIC -o ' . escapeshellarg($lib) . ' ' .
        escapeshellarg(__DIR__ . '/websocket_broadcast_short_write.c') . ' -ldl', $output, $rc);
    if ($rc !== 0) throw new RuntimeException('fixture build failed');
    $server = king_server_websocket_wire_start_server('oo-broadcast-shutdown', 1, null, ['LD_PRELOAD' => $lib]);
    try {
        $url = 'ws://127.0.0.1:' . $server['port'] . '/chat';
        $first = king_server_websocket_wire_connect_retry($url);
        $second = king_server_websocket_wire_connect_retry($url);
        var_dump(king_client_websocket_receive($second, 1000));
        var_dump(king_client_websocket_receive($second, 1000));
        var_dump(king_client_websocket_receive($first, 1000));
    } finally {
        king_server_websocket_wire_stop_server($server);
    }
} finally {
    unlink($lib);
}
?>
--EXPECT--
string(11) "fanout-text"
string(13) "fanout-binary"
bool(false)
