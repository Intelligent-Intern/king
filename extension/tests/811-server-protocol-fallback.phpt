--TEST--
King HTTPS service binds HTTP/3 by default and negotiates only explicitly enabled TCP fallbacks
--SKIPIF--
<?php
if (!getenv('KING_LSQUIC_LIBRARY') || !getenv('KING_TEST_AIOQUIC_PYTHON')) die('skip LSQUIC and aioquic required');
if (!str_contains((string)shell_exec('/usr/bin/curl --version'), 'HTTP2')) die('skip HTTP/2-enabled curl required');
?>
--FILE--
<?php
ob_start();
(new ReflectionExtension('king'))->info();
$info = ob_get_clean();
foreach (['H1' => 'HTTP/1.1', 'H2' => 'HTTP/2'] as $name => $label) {
    putenv('KING_TEST_SERVER_' . $name . '=' . (str_contains($info, "Native TCP $label => enabled") ? '1' : '0'));
}
passthru(escapeshellarg(getenv('KING_TEST_AIOQUIC_PYTHON')) . ' -B ' . escapeshellarg(__DIR__ . '/server_protocols_peer.py') . ' ' . escapeshellarg(PHP_BINARY), $status);
if ($status) throw new RuntimeException('HTTPS protocol matrix failed');
?>
--EXPECT--
OK
