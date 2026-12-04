--TEST--
ML-DSA-44, ML-DSA-65 and ML-DSA-87 sign and verify with contexts
--SKIPIF--
<?php
if (!extension_loaded('king')) die('skip king extension required');
if (!king_pqc_xwing_available()) die('skip pinned BoringSSL provider unavailable');
?>
--FILE--
<?php
$p = (new ReflectionFunction('king_pqc_mldsa_sign'))->getParameters()[1];
var_dump(count($p->getAttributes('SensitiveParameter')) === (PHP_VERSION_ID >= 80200 ? 1 : 0));
foreach ([44, 65, 87] as $level) {
    $keys = king_pqc_mldsa_keypair($level);
    $sig = king_pqc_mldsa_sign($level, $keys['private_seed'], "message\0binary", 'king-test');
    printf("%d %d %d %d\n", $level, strlen($keys['public_key']), strlen($keys['private_seed']), strlen($sig));
    var_dump(king_pqc_mldsa_verify($level, $keys['public_key'], "message\0binary", $sig, 'king-test'));
    var_dump(!king_pqc_mldsa_verify($level, $keys['public_key'], 'wrong', $sig, 'king-test'));
    var_dump(!king_pqc_mldsa_verify($level, $keys['public_key'], "message\0binary", $sig, 'wrong'));
    $sig[0] = chr(ord($sig[0]) ^ 1);
    var_dump(!king_pqc_mldsa_verify($level, $keys['public_key'], "message\0binary", $sig, 'king-test'));
    try { king_pqc_mldsa_sign($level, 'bad', 'm'); echo "unexpected\n"; } catch (ValueError $e) { echo "rejected\n"; }
    try { king_pqc_mldsa_sign($level, $keys['private_seed'], 'm', str_repeat('x', 256)); echo "unexpected\n"; } catch (ValueError $e) { echo "rejected\n"; }
}
try { king_pqc_mldsa_keypair(12); echo "unexpected\n"; } catch (ValueError $e) { echo "invalid-level\n"; }
?>
--EXPECT--
bool(true)
44 1312 32 2420
bool(true)
bool(true)
bool(true)
bool(true)
rejected
rejected
65 1952 32 3309
bool(true)
bool(true)
bool(true)
bool(true)
rejected
rejected
87 2592 32 4627
bool(true)
bool(true)
bool(true)
bool(true)
rejected
rejected
invalid-level
