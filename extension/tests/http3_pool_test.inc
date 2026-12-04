<?php
require __DIR__ . '/http3_test_helper.inc';
$f = king_http3_create_fixture([]);
$probe = stream_socket_server('udp://127.0.0.1:0', $errno, $err, STREAM_SERVER_BIND);
[, $port] = king_http3_parse_socket_name(stream_socket_get_name($probe, false));
fclose($probe);
$ini = $f['dir'] . '/php.ini';
file_put_contents($ini, 'extension="' . dirname(__DIR__) . '/modules/king.so"' . "\n{$poolIni}\ndisplay_errors=0\nlog_errors=1\nerror_log=" . $f['dir'] . "/php-errors.log\n");
file_put_contents($f['dir'] . '/bad.php', '<?php exit(12);');
$env = array_replace(getenv(), ['PHPRC' => $ini, 'PHP_INI_SCAN_DIR' => $f['root'],
    'KING_TEST_POOL_DIR' => $f['dir']]);
$p = proc_open([PHP_BINARY,
    '-d', 'king.security_allow_config_override=1', __DIR__ . '/http3_pool_server.inc',
    (string)$port, $f['cert'], $f['key']], [['pipe','r'],['pipe','w'],['pipe','w']], $pipes, null, $env);
try {
    stream_set_timeout($pipes[1], 5);
    $ready = fgets($pipes[1]);
    if ($ready !== "READY\n") throw new RuntimeException("unexpected startup output: " . $ready);
    $peer = proc_open([getenv('KING_TEST_AIOQUIC_PYTHON') ?: 'python3',
        '-B', __DIR__ . '/' . $peerScript, (string)$port, $f['cert'], $f['dir']], [], $unused);
    if (proc_close($peer) !== 0) throw new RuntimeException('worker pool peer failed');
    fwrite($pipes[0], "stop\n");
} finally {
    fclose($pipes[0]);
    // EOF on the control pipe also requests a clean stop after an assertion failure.
    echo stream_get_contents($pipes[1]);
    fclose($pipes[1]);
    echo stream_get_contents($pipes[2]);
    fclose($pipes[2]);
    $exitCode = proc_close($p);
    $pids = file_exists($f['dir'].'/pids') ? file($f['dir'].'/pids', FILE_IGNORE_NEW_LINES) : [];
    foreach (glob($f['dir'].'/*') as $path) if (is_file($path)) unlink($path);
    @rmdir($f['root']);
    @rmdir($f['dir']);
    if (count(array_unique($pids)) !== $expectedWorkers) throw new RuntimeException("expected $expectedWorkers independent PHP workers, got " . count(array_unique($pids)));
    if ($exitCode !== 0) throw new RuntimeException("listener exited with $exitCode");
}
