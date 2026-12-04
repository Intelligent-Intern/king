--TEST--
Server binary frames preserve payloads at the short and extended length boundaries
--FILE--
<?php
require __DIR__ . '/server_websocket_wire_helper.inc';
$sizes = [0, 1, 124, 125, 126, 127];
$server = king_server_websocket_wire_start_server('echo-binary-sizes', count($sizes));
try {
    $ws = king_server_websocket_wire_connect_retry('ws://127.0.0.1:' . $server['port'] . '/echo');
    foreach ($sizes as $length) {
        $payload = substr(str_repeat("\x00\xff", 64), 0, $length);
        if (!king_client_websocket_send($ws, $payload, true) ||
            king_client_websocket_receive($ws, 1000) !== $payload) {
            throw new RuntimeException("Unexpected echo for $length bytes");
        }
    }
    king_client_websocket_close($ws);
} finally {
    king_server_websocket_wire_stop_server($server);
}
echo "OK\n";
?>
--EXPECT--
OK
