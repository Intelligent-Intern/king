--TEST--
King HTTPS selects TCP certificates by SNI and binds each authority to its own host
--SKIPIF--
<?php
if (!getenv('KING_LSQUIC_LIBRARY') || !str_contains((string)shell_exec('/usr/bin/curl --version'), 'HTTP2')) die('skip LSQUIC and HTTP/2 curl required');
ob_start();
(new ReflectionExtension('king'))->info();
$info = ob_get_clean();
foreach (['HTTP/1.1', 'HTTP/2'] as $label) {
    if (!str_contains($info, "Native TCP $label => enabled")) die('skip both TCP protocols required');
}
?>
--FILE--
<?php
passthru('python3 -B ' . escapeshellarg(__DIR__ . '/server_vhosts_peer.py') . ' ' . escapeshellarg(PHP_BINARY), $status);
if ($status) throw new RuntimeException('TLS virtual host checks failed');
?>
--EXPECT--
OK
