--TEST--
ML-KEM-768 and ML-KEM-1024 encapsulate and validate inputs
--SKIPIF--
<?php
if (!extension_loaded('king')) die('skip king extension required');
if (!king_pqc_xwing_available()) die('skip pinned BoringSSL provider unavailable');
?>
--FILE--
<?php
$p = (new ReflectionFunction('king_pqc_mlkem_decapsulate'))->getParameters()[1];
var_dump(count($p->getAttributes('SensitiveParameter')) === (PHP_VERSION_ID >= 80200 ? 1 : 0));
foreach ([768, 1024] as $level) {
    $keys = king_pqc_mlkem_keypair($level);
    $enc = king_pqc_mlkem_encapsulate($level, $keys['public_key']);
    $secret = king_pqc_mlkem_decapsulate($level, $keys['private_seed'], $enc['ciphertext']);
    printf("%d %d %d %d %d\n", $level, strlen($keys['public_key']), strlen($keys['private_seed']), strlen($enc['ciphertext']), strlen($secret));
    var_dump(hash_equals($secret, $enc['shared_secret']));
    $tampered = $enc['ciphertext']; $tampered[0] = chr(ord($tampered[0]) ^ 1);
    var_dump(!hash_equals($secret, king_pqc_mlkem_decapsulate($level, $keys['private_seed'], $tampered)));
    foreach ([fn() => king_pqc_mlkem_encapsulate($level, 'bad'),
              fn() => king_pqc_mlkem_decapsulate($level, 'bad', $enc['ciphertext']),
              fn() => king_pqc_mlkem_decapsulate($level, $keys['private_seed'], 'bad')] as $f) {
        try { $f(); echo "unexpected\n"; } catch (ValueError $e) { echo "rejected\n"; }
    }
    try { king_pqc_mlkem_encapsulate($level, str_repeat("\xff", strlen($keys['public_key']))); echo "unexpected\n"; }
    catch (RuntimeException $e) { echo "invalid-key\n"; }
}
try { king_pqc_mlkem_keypair(512); echo "unexpected\n"; } catch (ValueError $e) { echo "invalid-level\n"; }
?>
--EXPECT--
bool(true)
768 1184 64 1088 32
bool(true)
bool(true)
rejected
rejected
rejected
invalid-key
1024 1568 64 1568 32
bool(true)
bool(true)
rejected
rejected
rejected
invalid-key
invalid-level
