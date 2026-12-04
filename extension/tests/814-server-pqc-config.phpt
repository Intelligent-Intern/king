--TEST--
Server PQC config snapshots validate policy, reject malformed values and preserve previous settings
--INI--
king.security_allow_config_override=1
--FILE--
<?php
$default = new King\Config();
$config = new King\Config(['tls_server_pqc_policy' => 'required']);
var_dump($default->get('tls.server_pqc_policy'), $config->toArray()['tls.server_pqc_policy']);
foreach (['disabled', 'preferred', 'required'] as $value) {
    $config->set('tls.server_pqc_policy', $value);
    var_dump($config->get('tls.server_pqc_policy'));
}
foreach (['', 0, true, 'Required', "required\0suffix"] as $invalid) {
    try {
        $config->set('tls.server_pqc_policy', $invalid);
        echo "invalid policy accepted\n";
    } catch (Throwable $e) {
        echo $config->get('tls.server_pqc_policy'), "\n";
    }
}
?>
--EXPECT--
string(9) "preferred"
string(8) "required"
string(8) "disabled"
string(9) "preferred"
string(8) "required"
required
required
required
required
required
