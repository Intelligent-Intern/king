--TEST--
System required policy rejects weaker snapshots and listeners without hybrid TLS before application dispatch
--INI--
king.tls_server_pqc_policy=required
king.security_allow_config_override=1
--FILE--
<?php
foreach (['disabled', 'preferred'] as $policy) {
    try {
        new King\Config(['tls.server_pqc_policy' => $policy]);
        echo "downgrade accepted\n";
    } catch (Throwable $e) {
        echo "rejected\n";
    }
}
foreach (['king_http1_server_listen', 'king_http2_server_listen', 'king_http3_server_listen',
          'king_http1_server_listen_once', 'king_http2_server_listen_once'] as $listen) {
    var_dump($listen('127.0.0.1', 8443, null, static function () { echo "unexpected handler call\n"; }));
    var_dump(str_contains(king_get_last_error(), 'cannot enforce'));
}
try {
    (new King\WebSocket\Server('127.0.0.1', 8443))->accept();
    echo "plaintext WebSocket accepted\n";
} catch (Throwable $e) {
    var_dump(str_contains($e->getMessage(), 'cannot enforce'));
}
?>
--EXPECT--
rejected
rejected
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
bool(true)
bool(true)
