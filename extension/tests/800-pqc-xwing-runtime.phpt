--TEST--
X-Wing performs native encapsulation and rejects malformed inputs
--SKIPIF--
<?php
if (!extension_loaded('king')) die('skip king extension required');
if (!king_pqc_xwing_available()) die('skip pinned BoringSSL provider unavailable');
?>
--FILE--
<?php
$c = king_pqc_capabilities();
var_dump($c['provider'] === 'boringssl' && $c['xwing'] && $c['mlkem768'] && $c['mlkem1024'] && $c['mldsa44'] && $c['mldsa65'] && $c['mldsa87']);
$param = (new ReflectionFunction('king_pqc_xwing_decapsulate'))->getParameters()[0];
var_dump(count($param->getAttributes('SensitiveParameter')) === (PHP_VERSION_ID >= 80200 ? 1 : 0));
$keys = king_pqc_xwing_keypair();
$enc = king_pqc_xwing_encapsulate($keys['public_key']);
$secret = king_pqc_xwing_decapsulate($keys['private_key'], $enc['ciphertext']);
var_dump(strlen($keys['public_key']), strlen($keys['private_key']), strlen($enc['ciphertext']), strlen($secret));
var_dump(hash_equals($secret, $enc['shared_secret']));
foreach ([fn() => king_pqc_xwing_encapsulate('bad'),
          fn() => king_pqc_xwing_decapsulate('bad', $enc['ciphertext']),
          fn() => king_pqc_xwing_decapsulate($keys['private_key'], 'bad')] as $f) {
    try { $f(); echo "unexpected\n"; } catch (ValueError $e) { echo "rejected\n"; }
}
try { king_pqc_xwing_encapsulate(str_repeat("\xff", 1216)); echo "unexpected\n"; }
catch (RuntimeException $e) { echo "invalid-key\n"; }
$tampered = $enc['ciphertext'];
$tampered[0] = chr(ord($tampered[0]) ^ 1);
var_dump(!hash_equals($secret, king_pqc_xwing_decapsulate($keys['private_key'], $tampered)));
$other = king_pqc_xwing_keypair();
var_dump(!hash_equals($secret, king_pqc_xwing_decapsulate($other['private_key'], $enc['ciphertext'])));
?>
--EXPECT--
bool(true)
bool(true)
int(1216)
int(32)
int(1120)
int(32)
bool(true)
rejected
rejected
rejected
invalid-key
bool(true)
bool(true)
