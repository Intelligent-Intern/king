--TEST--
X-Wing explicitly reports an unavailable provider
--SKIPIF--
<?php
if (!extension_loaded('king')) die('skip king extension required');
if (king_pqc_xwing_available()) die('skip BoringSSL provider available');
?>
--FILE--
<?php
var_dump(king_pqc_xwing_available());
$c = king_pqc_capabilities();
var_dump($c['provider'] === 'unavailable' && !$c['xwing'] && !$c['mlkem768'] && !$c['mlkem1024'] && !$c['mldsa44'] && !$c['mldsa65'] && !$c['mldsa87']);
foreach ([fn() => king_pqc_xwing_keypair(), fn() => king_pqc_xwing_encapsulate(''), fn() => king_pqc_xwing_decapsulate('', ''), fn() => king_pqc_mlkem_keypair(768), fn() => king_pqc_mlkem_encapsulate(768, ''), fn() => king_pqc_mlkem_decapsulate(768, '', ''), fn() => king_pqc_mldsa_keypair(65), fn() => king_pqc_mldsa_sign(65, '', ''), fn() => king_pqc_mldsa_verify(65, '', '', '')] as $f) {
    try { $f(); echo "unexpected\n"; } catch (RuntimeException $e) { echo "unavailable\n"; }
}
?>
--EXPECT--
bool(false)
bool(true)
unavailable
unavailable
unavailable
unavailable
unavailable
unavailable
unavailable
unavailable
unavailable
