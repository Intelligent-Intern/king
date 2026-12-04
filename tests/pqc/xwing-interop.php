<?php
declare(strict_types=1);
if ($argc !== 2 || !is_file($argv[1])) {
    fwrite(STDERR, "Usage: php -d extension=king.so xwing-interop.php /path/to/pqcrypto_compat/vendor/autoload.php\n");
    exit(2);
}
require $argv[1];
use ParagonIE\PQCrypto\XWing;
use ParagonIE\PQCrypto\XWing\DecapsulationKey;
use ParagonIE\PQCrypto\XWing\EncapsulationKey;
if (!king_pqc_xwing_available()) throw new RuntimeException('King BoringSSL provider unavailable');
for ($i = 0; $i < 5; $i++) {
    $king = king_pqc_xwing_keypair();
    $foreign = XWing::encapsulate(new EncapsulationKey($king['public_key']));
    $kingSecret = king_pqc_xwing_decapsulate($king['private_key'], $foreign['ciphertext']);
    if (!hash_equals($foreign['sharedKey'], $kingSecret)) throw new RuntimeException('Foreign encapsulation mismatch');
    [$foreignPrivate, $foreignPublic] = XWing::generateKeypair();
    $encapsulation = king_pqc_xwing_encapsulate($foreignPublic->bytes());
    $foreignSecret = XWing::decapsulate($foreignPrivate, $encapsulation['ciphertext']);
    if (!hash_equals($encapsulation['shared_secret'], $foreignSecret)) throw new RuntimeException('King encapsulation mismatch');
}
echo "X-Wing bidirectional interoperability passed (five rounds)\n";
