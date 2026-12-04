--TEST--
An absolute HTTP/3 read deadline releases an unfinished stream and preserves its connection
--SKIPIF--
<?php
if (PHP_OS_FAMILY !== 'Linux' || !shell_exec('command -v cc')) die('skip requires Linux and cc');
if (!getenv('KING_LSQUIC_LIBRARY') || !extension_loaded('king')) die('skip LSQUIC build required');
if (!trim((string)shell_exec('command -v openssl'))) die('skip openssl required');
exec(escapeshellarg(getenv('KING_TEST_AIOQUIC_PYTHON') ?: 'python3') . ' -c "import aioquic" 2>/dev/null', $output, $status);
if ($status !== 0) die('skip aioquic test peer required');
?>
--INI--
king.security_allow_config_override=1
--FILE--
<?php
require __DIR__ . '/http3_test_helper.inc';
$f = king_http3_create_fixture([]);
$clock = $f['cert'] . '.advance-clock';
$lib = $f['cert'] . '.clock.so';
exec('cc -shared -fPIC -o ' . escapeshellarg($lib) . ' ' .
    escapeshellarg(__DIR__ . '/http3_read_clock.c') . ' -ldl', $output, $rc);
if ($rc !== 0) throw new RuntimeException('fixture build failed');
$probe = stream_socket_server('udp://127.0.0.1:0', $errno, $err, STREAM_SERVER_BIND);
[, $port] = king_http3_parse_socket_name(stream_socket_get_name($probe, false));
fclose($probe);
$p = proc_open([PHP_BINARY, '-n', '-d', 'extension=' . dirname(__DIR__) . '/modules/king.so',
    '-d', 'king.security_allow_config_override=1', __DIR__ . '/http3_persistent_server.inc',
    (string)$port, $f['cert'], $f['key']], [['pipe','r'],['pipe','w'],['pipe','w']], $pipes, null, array_merge(getenv(), [
        'LD_PRELOAD' => $lib, 'KING_TEST_READ_CLOCK' => $clock,
    ]));
try {
    stream_set_timeout($pipes[1], 5);
    if (fgets($pipes[1]) !== "READY\n") throw new RuntimeException('startup failed');
    $peer = proc_open([getenv('KING_TEST_AIOQUIC_PYTHON') ?: 'python3',
        __DIR__ . '/http3_read_clock_peer.py', (string)$port, $f['cert'], $clock], [], $unused);
    if (proc_close($peer) !== 0) throw new RuntimeException('read deadline check failed');
    fwrite($pipes[0], "stop\n");
    echo fgets($pipes[1]);
} finally {
    fclose($pipes[0]);
    // EOF on the control pipe also requests a clean stop after an assertion failure.
    echo stream_get_contents($pipes[1]);
    fclose($pipes[1]);
    echo stream_get_contents($pipes[2]);
    fclose($pipes[2]);
    $exitCode = proc_close($p);
    if (is_file($clock)) unlink($clock);
    unlink($lib);
    king_http3_destroy_fixture($f);
    if ($exitCode !== 0) throw new RuntimeException("listener exited with $exitCode");
}
?>
--EXPECT--
CLOSED 2
