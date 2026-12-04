--TEST--
Server TLS 1.3 group, certificate, resumption and fail-closed policy over native H1, H2 and H3
--SKIPIF--
<?php
if (!getenv('KING_TEST_PQC_PEER') || !getenv('KING_LSQUIC_LIBRARY')) die('skip build the independent PQC wire peer and LSQUIC');
ob_start();
(new ReflectionExtension('king'))->info();
$info = ob_get_clean();
foreach (['HTTP/1.1', 'HTTP/2'] as $protocol) {
    if (!str_contains($info, "Native TCP $protocol => enabled")) die('skip native TCP parsers required');
}
?>
--FILE--
<?php
passthru('python3 -B ' . escapeshellarg(__DIR__ . '/server_pqc_policy_peer.py') . ' ' . escapeshellarg(PHP_BINARY), $status);
if ($status) throw new RuntimeException('TLS policy wire test failed');
?>
--EXPECT--
OK
