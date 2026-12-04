--TEST--
Server fallback configuration uses isolated snapshots and strict booleans
--INI--
king.security_allow_config_override=1
--FILE--
<?php
$defaults = new King\Config();
$custom = new King\Config(['tcp.server_http2_fallback' => true, 'tcp_server_http1_fallback' => true]);
foreach (['tcp.server_http1_fallback', 'tcp.server_http2_fallback'] as $key) {
    var_dump($defaults->get($key), $custom->get($key), $custom->toArray()[$key]);
    try {
        $custom->set($key, 'false');
        echo "accepted invalid value\n";
    } catch (Throwable $e) {
        var_dump($custom->get($key)); // Invalid input preserves the snapshot.
    }
}
?>
--EXPECT--
bool(false)
bool(true)
bool(true)
bool(true)
bool(false)
bool(true)
bool(true)
bool(true)
