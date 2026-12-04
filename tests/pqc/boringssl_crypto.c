/* Native provider capability tests; no new cryptographic implementation. */
#include <openssl/crypto.h>
#include <openssl/mlkem.h>
#include <openssl/mldsa.h>
#include <openssl/xwing.h>
#include <stdio.h>

int main(void)
{
    uint8_t a[MLKEM_SHARED_SECRET_BYTES], b[MLKEM_SHARED_SECRET_BYTES];
    uint8_t pub768[MLKEM768_PUBLIC_KEY_BYTES], ct768[MLKEM768_CIPHERTEXT_BYTES];
    struct MLKEM768_private_key sk768;
    struct MLKEM768_public_key pk768;
    MLKEM768_generate_key(pub768, NULL, &sk768);
    MLKEM768_public_from_private(&pk768, &sk768);
    MLKEM768_encap(ct768, a, &pk768);
    if (!MLKEM768_decap(b, ct768, sizeof(ct768), &sk768) || CRYPTO_memcmp(a, b, sizeof(a))) return 1;
    if (MLKEM768_decap(b, ct768, sizeof(ct768) - 1, &sk768)) return 2;

    uint8_t pub1024[MLKEM1024_PUBLIC_KEY_BYTES], ct1024[MLKEM1024_CIPHERTEXT_BYTES];
    struct MLKEM1024_private_key sk1024;
    struct MLKEM1024_public_key pk1024;
    MLKEM1024_generate_key(pub1024, NULL, &sk1024);
    MLKEM1024_public_from_private(&pk1024, &sk1024);
    MLKEM1024_encap(ct1024, a, &pk1024);
    if (!MLKEM1024_decap(b, ct1024, sizeof(ct1024), &sk1024) || CRYPTO_memcmp(a, b, sizeof(a))) return 3;
    if (MLKEM1024_decap(b, ct1024, sizeof(ct1024) - 1, &sk1024)) return 4;

    uint8_t xpub[XWING_PUBLIC_KEY_BYTES], xct[XWING_CIPHERTEXT_BYTES];
    struct XWING_private_key xsk;
    if (!XWING_generate_key(xpub, &xsk) || !XWING_encap(xct, a, xpub) ||
        !XWING_decap(b, xct, &xsk) || CRYPTO_memcmp(a, b, sizeof(a))) return 5;

    uint8_t dpub[MLDSA65_PUBLIC_KEY_BYTES], seed[MLDSA_SEED_BYTES], signature[MLDSA65_SIGNATURE_BYTES];
    struct MLDSA65_private_key dsk;
    struct MLDSA65_public_key dpk;
    static const uint8_t msg[] = "king-pqc-test";
    if (!MLDSA65_generate_key(dpub, seed, &dsk) || !MLDSA65_public_from_private(&dpk, &dsk) ||
        !MLDSA65_sign(signature, &dsk, msg, sizeof(msg), NULL, 0) ||
        !MLDSA65_verify(&dpk, signature, sizeof(signature), msg, sizeof(msg), NULL, 0)) return 6;
    signature[0] ^= 1;
    if (MLDSA65_verify(&dpk, signature, sizeof(signature), msg, sizeof(msg), NULL, 0)) return 7;
    OPENSSL_cleanse(&sk768, sizeof(sk768)); OPENSSL_cleanse(&sk1024, sizeof(sk1024));
    OPENSSL_cleanse(&xsk, sizeof(xsk)); OPENSSL_cleanse(&dsk, sizeof(dsk));
    OPENSSL_cleanse(a, sizeof(a)); OPENSSL_cleanse(b, sizeof(b)); OPENSSL_cleanse(seed, sizeof(seed));
    puts("ML-KEM-768/1024, X-Wing and ML-DSA-65: round trips and rejection checks passed");
    return 0;
}
