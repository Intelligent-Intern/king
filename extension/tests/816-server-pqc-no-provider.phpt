--TEST--
Required server policy fails explicitly in a build without LSQUIC
--SKIPIF--
<?php
ob_start();
(new ReflectionExtension('king'))->info();
$info = ob_get_clean();
if (!str_contains($info, 'QUIC backend => not built')) die('skip requires a provider-free build');
?>
--INI--
king.tls_server_pqc_policy=required
--FILE--
<?php
var_dump(king_http3_server_listen_once('127.0.0.1', 8443, null, static function () { echo 'unexpected'; }));
var_dump(str_contains(king_get_last_error(), 'LSQUIC-enabled'));
var_dump(king_http3_server_open('127.0.0.1', 8443, null));
var_dump(str_contains(king_get_last_error(), 'LSQUIC'));
?>
--EXPECT--
bool(false)
bool(true)
bool(false)
bool(true)
