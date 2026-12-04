<?php
declare(strict_types=1);
if ($argc !== 2 || !is_file($argv[1])) {
    fwrite(STDERR, "Usage: php -d extension=king.so mldsa-interop.php /path/to/pqcrypto_compat/vendor/autoload.php\n");
    exit(2);
}
require $argv[1];
if (!king_pqc_xwing_available()) throw new RuntimeException('King BoringSSL provider unavailable');
foreach ([44, 65, 87] as $level) {
    $providerClass = 'ParagonIE\\PQCrypto\\MLDSA' . $level;
    $verificationClass = 'ParagonIE\\PQCrypto\\MLDSA' . $level . '\\VerificationKey';
    $signatureClass = 'ParagonIE\\PQCrypto\\MLDSA' . $level . '\\Signature';
    $provider = new $providerClass();
    for ($i = 0; $i < 5; $i++) {
        $message = "King interoperable signature\0" . $i;
        $context = 'king-interop';
        $king = king_pqc_mldsa_keypair($level);
        $sig = king_pqc_mldsa_sign($level, $king['private_seed'], $message, $context);
        $foreignVerifier = $verificationClass::fromBytes($king['public_key']);
        if (!$foreignVerifier->verify($signatureClass::fromBytes($sig), $message, $context)) {
            throw new RuntimeException('Foreign verification failed');
        }
        $foreign = $provider->keyGen();
        $foreignSig = $foreign['signingKey']->sign($message, $context)->bytes();
        if (!king_pqc_mldsa_verify($level, $foreign['verificationKey']->bytes(), $message, $foreignSig, $context)) {
            throw new RuntimeException('King verification failed');
        }
    }
    echo "ML-DSA-$level bidirectional interoperability passed (five rounds)\n";
}
