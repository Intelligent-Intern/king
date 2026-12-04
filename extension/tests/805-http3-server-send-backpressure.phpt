--TEST--
HTTP/3 server retries a temporarily blocked UDP send without failing the request
--SKIPIF--
<?php
if (PHP_OS_FAMILY !== 'Linux') die('skip LD_PRELOAD fault injection requires Linux');
if (!extension_loaded('king')) die('skip king extension required');
if (!getenv('KING_LSQUIC_LIBRARY')) die('skip LSQUIC runtime required');
if (trim((string) shell_exec('command -v cc')) === '') die('skip C compiler required');
if (trim((string) shell_exec('command -v openssl')) === '') die('skip openssl required');
?>
--INI--
king.security_allow_config_override=1
--FILE--
<?php
require __DIR__ . '/http3_test_helper.inc';
require __DIR__ . '/http3_server_wire_helper.inc';
$lib = tempnam(sys_get_temp_dir(), 'king-h3-eagain-');
$marker = $lib . '.marker';
$source = __DIR__ . '/http3_sendmsg_eagain.c';
exec('cc -shared -fPIC -o ' . escapeshellarg($lib) . ' ' . escapeshellarg($source) . ' -ldl', $out, $status);
if ($status !== 0) throw new RuntimeException('fault injection build failed');
$fixture = king_http3_create_fixture([]);
$cfg = king_new_config(['tls_default_ca_file' => $fixture['cert']]);
$previous = getenv('LD_PRELOAD');
$server = null;
try {
    putenv('LD_PRELOAD=' . $lib);
    putenv('KING_TEST_EAGAIN_MARKER=' . $marker);
    $server = king_http3_server_wire_start_server($fixture['cert'], $fixture['key']);
    $previous === false ? putenv('LD_PRELOAD') : putenv('LD_PRELOAD=' . $previous);
    putenv('KING_TEST_EAGAIN_MARKER');
    $response = king_http3_request_send(
        'https://localhost:' . $server['port'] . '/wire', 'POST',
        ['x-mode' => 'wire-h3'], 'payload',
        ['connection_config' => $cfg, 'connect_timeout_ms' => 10000, 'timeout_ms' => 30000]
    );
    var_dump($response['status'], $response['body']);
    $capture = king_http3_server_wire_stop_server($server);
    $server = null;
    var_dump($capture['listen_result'], file_get_contents($marker) === '1');
} finally {
    $previous === false ? putenv('LD_PRELOAD') : putenv('LD_PRELOAD=' . $previous);
    putenv('KING_TEST_EAGAIN_MARKER');
    if ($server !== null) king_http3_server_wire_stop_server($server);
    king_http3_destroy_fixture($fixture);
    unlink($lib);
    if (is_file($marker)) unlink($marker);
}
?>
--EXPECT--
int(201)
string(13) "reply:payload"
bool(true)
bool(true)
