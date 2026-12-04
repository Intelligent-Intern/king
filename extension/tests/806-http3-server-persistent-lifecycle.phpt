--TEST--
A single persistent LSQUIC listener serves separate clients and releases the UDP port
--SKIPIF--
<?php
if (!getenv('KING_LSQUIC_LIBRARY') || !extension_loaded('king')) die('skip LSQUIC build required');
if (!trim((string)shell_exec('command -v openssl'))) die('skip openssl required');
?>
--INI--
king.security_allow_config_override=1
--FILE--
<?php
require __DIR__ . '/http3_test_helper.inc';
$f = king_http3_create_fixture([]);
$probe = stream_socket_server('udp://127.0.0.1:0', $errno, $err, STREAM_SERVER_BIND);
[, $port] = king_http3_parse_socket_name(stream_socket_get_name($probe, false));
fclose($probe);
$p = proc_open([PHP_BINARY, '-n', '-d', 'extension=' . dirname(__DIR__) . '/modules/king.so',
    '-d', 'king.security_allow_config_override=1', __DIR__ . '/http3_persistent_server.inc',
    (string)$port, $f['cert'], $f['key']], [['pipe','r'],['pipe','w'],['pipe','w']], $pipes);
try {
    stream_set_timeout($pipes[1], 5);
    if (fgets($pipes[1]) !== "READY\n") throw new RuntimeException('startup failed');
    $cfg = king_new_config(['tls_default_ca_file' => $f['cert']]);
    for ($i = 1; $i <= 8; ++$i) {
        $r = king_http3_request_send("https://127.0.0.1:$port/request/$i", 'POST', [],
            "data$i", ['connection_config' => $cfg, 'timeout_ms' => 3000]);
        if ($r['status'] !== 201 || $r['body'] !== "$i /request/$i data$i")
            throw new RuntimeException('unexpected HTTP/3 response');
    }
    fwrite($pipes[0], "stop\n");
    echo fgets($pipes[1]);
} finally {
    fclose($pipes[0]);
    // EOF on the control pipe also requests a clean stop after an assertion failure.
    fclose($pipes[1]);
    echo stream_get_contents($pipes[2]);
    fclose($pipes[2]);
    $exitCode = proc_close($p);
    king_http3_destroy_fixture($f);
    if ($exitCode !== 0) throw new RuntimeException("listener exited with $exitCode");
}
?>
--EXPECT--
CLOSED 8
