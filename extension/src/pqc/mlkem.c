/* ML-KEM key material and operations are supplied by BoringSSL. */
#ifdef HAVE_CONFIG_H
#include "config.h"
#endif
#include "php.h"
#include "pqc/index.h"
#include "zend_exceptions.h"
#include <ext/spl/spl_exceptions.h>
#include <openssl/ssl.h>

#if defined(OPENSSL_IS_BORINGSSL) && defined(KING_HTTP3_BACKEND_LSQUIC)
#include <openssl/bytestring.h>
#include <openssl/crypto.h>
#include <openssl/mlkem.h>
#define KING_MLKEM_AVAILABLE 1
#else
#define KING_MLKEM_AVAILABLE 0
#endif

PHP_FUNCTION(king_pqc_mlkem_keypair)
{
    zend_long level;
    ZEND_PARSE_PARAMETERS_START(1, 1) Z_PARAM_LONG(level) ZEND_PARSE_PARAMETERS_END();
#if KING_MLKEM_AVAILABLE
    if (level != 768 && level != 1024) {
        zend_argument_value_error(1, "must be 768 or 1024");
        RETURN_THROWS();
    }
    uint8_t seed[MLKEM_SEED_BYTES], public_key[MLKEM1024_PUBLIC_KEY_BYTES];
    size_t public_len;
    if (level == 768) {
        struct MLKEM768_private_key key;
        MLKEM768_generate_key(public_key, seed, &key);
        OPENSSL_cleanse(&key, sizeof(key));
        public_len = MLKEM768_PUBLIC_KEY_BYTES;
    } else {
        struct MLKEM1024_private_key key;
        MLKEM1024_generate_key(public_key, seed, &key);
        OPENSSL_cleanse(&key, sizeof(key));
        public_len = MLKEM1024_PUBLIC_KEY_BYTES;
    }
    array_init(return_value);
    add_assoc_stringl(return_value, "public_key", (const char *)public_key, public_len);
    add_assoc_stringl(return_value, "private_seed", (const char *)seed, sizeof(seed));
    OPENSSL_cleanse(seed, sizeof(seed));
#else
    zend_throw_exception(spl_ce_RuntimeException, "ML-KEM requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}

PHP_FUNCTION(king_pqc_mlkem_encapsulate)
{
    zend_long level;
    zend_string *public_key;
    ZEND_PARSE_PARAMETERS_START(2, 2) Z_PARAM_LONG(level) Z_PARAM_STR(public_key) ZEND_PARSE_PARAMETERS_END();
#if KING_MLKEM_AVAILABLE
    if (level != 768 && level != 1024) {
        zend_argument_value_error(1, "must be 768 or 1024");
        RETURN_THROWS();
    }
    size_t public_len = level == 768 ? MLKEM768_PUBLIC_KEY_BYTES : MLKEM1024_PUBLIC_KEY_BYTES;
    size_t ciphertext_len = level == 768 ? MLKEM768_CIPHERTEXT_BYTES : MLKEM1024_CIPHERTEXT_BYTES;
    if (ZSTR_LEN(public_key) != public_len) {
        zend_argument_value_error(2, "has an invalid length for the selected ML-KEM level");
        RETURN_THROWS();
    }
    uint8_t ciphertext[MLKEM1024_CIPHERTEXT_BYTES], secret[MLKEM_SHARED_SECRET_BYTES];
    CBS in;
    CBS_init(&in, (const uint8_t *)ZSTR_VAL(public_key), ZSTR_LEN(public_key));
    int ok;
    if (level == 768) {
        struct MLKEM768_public_key key;
        ok = MLKEM768_parse_public_key(&key, &in) && CBS_len(&in) == 0;
        if (ok) MLKEM768_encap(ciphertext, secret, &key);
    } else {
        struct MLKEM1024_public_key key;
        ok = MLKEM1024_parse_public_key(&key, &in) && CBS_len(&in) == 0;
        if (ok) MLKEM1024_encap(ciphertext, secret, &key);
    }
    if (!ok) {
        OPENSSL_cleanse(secret, sizeof(secret));
        zend_throw_exception(spl_ce_RuntimeException, "Invalid ML-KEM public key", 0);
        RETURN_THROWS();
    }
    array_init(return_value);
    add_assoc_stringl(return_value, "ciphertext", (const char *)ciphertext, ciphertext_len);
    add_assoc_stringl(return_value, "shared_secret", (const char *)secret, sizeof(secret));
    OPENSSL_cleanse(secret, sizeof(secret));
#else
    zend_throw_exception(spl_ce_RuntimeException, "ML-KEM requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}

PHP_FUNCTION(king_pqc_mlkem_decapsulate)
{
    zend_long level;
    zend_string *seed, *ciphertext;
    ZEND_PARSE_PARAMETERS_START(3, 3) Z_PARAM_LONG(level) Z_PARAM_STR(seed) Z_PARAM_STR(ciphertext) ZEND_PARSE_PARAMETERS_END();
#if KING_MLKEM_AVAILABLE
    if (level != 768 && level != 1024) {
        zend_argument_value_error(1, "must be 768 or 1024");
        RETURN_THROWS();
    }
    if (ZSTR_LEN(seed) != MLKEM_SEED_BYTES) {
        zend_argument_value_error(2, "must be an ML-KEM private seed of exactly %d bytes", MLKEM_SEED_BYTES);
        RETURN_THROWS();
    }
    size_t ciphertext_len = level == 768 ? MLKEM768_CIPHERTEXT_BYTES : MLKEM1024_CIPHERTEXT_BYTES;
    if (ZSTR_LEN(ciphertext) != ciphertext_len) {
        zend_argument_value_error(3, "has an invalid length for the selected ML-KEM level");
        RETURN_THROWS();
    }
    uint8_t secret[MLKEM_SHARED_SECRET_BYTES];
    int ok;
    if (level == 768) {
        struct MLKEM768_private_key key;
        ok = MLKEM768_private_key_from_seed(&key, (const uint8_t *)ZSTR_VAL(seed), ZSTR_LEN(seed)) &&
             MLKEM768_decap(secret, (const uint8_t *)ZSTR_VAL(ciphertext), ZSTR_LEN(ciphertext), &key);
        OPENSSL_cleanse(&key, sizeof(key));
    } else {
        struct MLKEM1024_private_key key;
        ok = MLKEM1024_private_key_from_seed(&key, (const uint8_t *)ZSTR_VAL(seed), ZSTR_LEN(seed)) &&
             MLKEM1024_decap(secret, (const uint8_t *)ZSTR_VAL(ciphertext), ZSTR_LEN(ciphertext), &key);
        OPENSSL_cleanse(&key, sizeof(key));
    }
    if (!ok) {
        OPENSSL_cleanse(secret, sizeof(secret));
        zend_throw_exception(spl_ce_RuntimeException, "ML-KEM decapsulation failed", 0);
        RETURN_THROWS();
    }
    RETVAL_STRINGL((const char *)secret, sizeof(secret));
    OPENSSL_cleanse(secret, sizeof(secret));
#else
    zend_throw_exception(spl_ce_RuntimeException, "ML-KEM requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}
