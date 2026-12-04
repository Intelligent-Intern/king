<?php
declare(strict_types=1);
if ($argc !== 2 || !is_file($argv[1])) {
    fwrite(STDERR, "Usage: php -d extension=king.so mlkem-interop.php /path/to/pqcrypto_compat/vendor/autoload.php\n");
    exit(2);
}
require $argv[1];
use ParagonIE\PQCrypto\MLKem768;
use ParagonIE\PQCrypto\MLKem1024;
use ParagonIE\PQCrypto\MLKem768\EncapsulationKey as Public768;
use ParagonIE\PQCrypto\MLKem1024\EncapsulationKey as Public1024;
if (!king_pqc_xwing_available()) throw new RuntimeException('King BoringSSL provider unavailable');
foreach ([768, 1024] as $level) {
    $provider = $level === 768 ? MLKem768::class : MLKem1024::class;
    $publicClass = $level === 768 ? Public768::class : Public1024::class;
    for ($i = 0; $i < 5; $i++) {
        $king = king_pqc_mlkem_keypair($level);
        $foreign = $provider::encapsulate(new $publicClass($king['public_key']));
        $kingSecret = king_pqc_mlkem_decapsulate($level, $king['private_seed'], $foreign['ciphertext']);
        if (!hash_equals($foreign['sharedKey'], $kingSecret)) throw new RuntimeException('Foreign encapsulation mismatch');
        [$foreignPrivate, $foreignPublic] = $provider::generateKeypair();
        $encapsulation = king_pqc_mlkem_encapsulate($level, $foreignPublic->bytes());
        $foreignSecret = $provider::decapsulate($foreignPrivate, $encapsulation['ciphertext']);
        if (!hash_equals($encapsulation['shared_secret'], $foreignSecret)) throw new RuntimeException('King encapsulation mismatch');
    }
    echo "ML-KEM-$level bidirectional interoperability passed (five rounds)\n";
}
