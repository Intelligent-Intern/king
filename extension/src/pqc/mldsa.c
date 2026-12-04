/* ML-DSA signing and verification are supplied by BoringSSL. */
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
#include <openssl/mldsa.h>
#define KING_MLDSA_AVAILABLE 1
#else
#define KING_MLDSA_AVAILABLE 0
#endif

PHP_FUNCTION(king_pqc_mldsa_keypair)
{
    zend_long level;
    ZEND_PARSE_PARAMETERS_START(1, 1) Z_PARAM_LONG(level) ZEND_PARSE_PARAMETERS_END();
#if KING_MLDSA_AVAILABLE
    if (level != 44 && level != 65 && level != 87) {
        zend_argument_value_error(1, "must be 44, 65 or 87");
        RETURN_THROWS();
    }
    uint8_t seed[MLDSA_SEED_BYTES], public_key[MLDSA87_PUBLIC_KEY_BYTES];
    size_t public_len;
    int ok;
    if (level == 44) {
        struct MLDSA44_private_key key;
        ok = MLDSA44_generate_key(public_key, seed, &key);
        OPENSSL_cleanse(&key, sizeof(key));
        public_len = MLDSA44_PUBLIC_KEY_BYTES;
    } else if (level == 65) {
        struct MLDSA65_private_key key;
        ok = MLDSA65_generate_key(public_key, seed, &key);
        OPENSSL_cleanse(&key, sizeof(key));
        public_len = MLDSA65_PUBLIC_KEY_BYTES;
    } else {
        struct MLDSA87_private_key key;
        ok = MLDSA87_generate_key(public_key, seed, &key);
        OPENSSL_cleanse(&key, sizeof(key));
        public_len = MLDSA87_PUBLIC_KEY_BYTES;
    }
    if (!ok) {
        OPENSSL_cleanse(seed, sizeof(seed));
        zend_throw_exception(spl_ce_RuntimeException, "ML-DSA key generation failed", 0);
        RETURN_THROWS();
    }
    array_init(return_value);
    add_assoc_stringl(return_value, "public_key", (const char *)public_key, public_len);
    add_assoc_stringl(return_value, "private_seed", (const char *)seed, sizeof(seed));
    OPENSSL_cleanse(seed, sizeof(seed));
#else
    zend_throw_exception(spl_ce_RuntimeException, "ML-DSA requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}

PHP_FUNCTION(king_pqc_mldsa_sign)
{
    zend_long level;
    zend_string *seed, *message, *context = NULL;
    ZEND_PARSE_PARAMETERS_START(3, 4) Z_PARAM_LONG(level) Z_PARAM_STR(seed) Z_PARAM_STR(message)
        Z_PARAM_OPTIONAL Z_PARAM_STR(context) ZEND_PARSE_PARAMETERS_END();
#if KING_MLDSA_AVAILABLE
    if (level != 44 && level != 65 && level != 87) {
        zend_argument_value_error(1, "must be 44, 65 or 87");
        RETURN_THROWS();
    }
    if (ZSTR_LEN(seed) != MLDSA_SEED_BYTES) {
        zend_argument_value_error(2, "must be an ML-DSA private seed of exactly %d bytes", MLDSA_SEED_BYTES);
        RETURN_THROWS();
    }
    if (context && ZSTR_LEN(context) > 255) {
        zend_argument_value_error(4, "must not exceed 255 bytes");
        RETURN_THROWS();
    }
    const uint8_t *ctx = context ? (const uint8_t *)ZSTR_VAL(context) : NULL;
    size_t ctx_len = context ? ZSTR_LEN(context) : 0;
    uint8_t signature[MLDSA87_SIGNATURE_BYTES];
    size_t signature_len;
    int ok;
    if (level == 44) {
        struct MLDSA44_private_key key;
        ok = MLDSA44_private_key_from_seed(&key, (const uint8_t *)ZSTR_VAL(seed), ZSTR_LEN(seed)) &&
             MLDSA44_sign(signature, &key, (const uint8_t *)ZSTR_VAL(message), ZSTR_LEN(message), ctx, ctx_len);
        OPENSSL_cleanse(&key, sizeof(key));
        signature_len = MLDSA44_SIGNATURE_BYTES;
    } else if (level == 65) {
        struct MLDSA65_private_key key;
        ok = MLDSA65_private_key_from_seed(&key, (const uint8_t *)ZSTR_VAL(seed), ZSTR_LEN(seed)) &&
             MLDSA65_sign(signature, &key, (const uint8_t *)ZSTR_VAL(message), ZSTR_LEN(message), ctx, ctx_len);
        OPENSSL_cleanse(&key, sizeof(key));
        signature_len = MLDSA65_SIGNATURE_BYTES;
    } else {
        struct MLDSA87_private_key key;
        ok = MLDSA87_private_key_from_seed(&key, (const uint8_t *)ZSTR_VAL(seed), ZSTR_LEN(seed)) &&
             MLDSA87_sign(signature, &key, (const uint8_t *)ZSTR_VAL(message), ZSTR_LEN(message), ctx, ctx_len);
        OPENSSL_cleanse(&key, sizeof(key));
        signature_len = MLDSA87_SIGNATURE_BYTES;
    }
    if (!ok) {
        zend_throw_exception(spl_ce_RuntimeException, "ML-DSA signing failed", 0);
        RETURN_THROWS();
    }
    RETURN_STRINGL((const char *)signature, signature_len);
#else
    zend_throw_exception(spl_ce_RuntimeException, "ML-DSA requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}

PHP_FUNCTION(king_pqc_mldsa_verify)
{
    zend_long level;
    zend_string *public_key, *message, *signature, *context = NULL;
    ZEND_PARSE_PARAMETERS_START(4, 5) Z_PARAM_LONG(level) Z_PARAM_STR(public_key) Z_PARAM_STR(message) Z_PARAM_STR(signature)
        Z_PARAM_OPTIONAL Z_PARAM_STR(context) ZEND_PARSE_PARAMETERS_END();
#if KING_MLDSA_AVAILABLE
    if (level != 44 && level != 65 && level != 87) {
        zend_argument_value_error(1, "must be 44, 65 or 87");
        RETURN_THROWS();
    }
    size_t public_len = level == 44 ? MLDSA44_PUBLIC_KEY_BYTES : (level == 65 ? MLDSA65_PUBLIC_KEY_BYTES : MLDSA87_PUBLIC_KEY_BYTES);
    size_t signature_len = level == 44 ? MLDSA44_SIGNATURE_BYTES : (level == 65 ? MLDSA65_SIGNATURE_BYTES : MLDSA87_SIGNATURE_BYTES);
    if (ZSTR_LEN(public_key) != public_len) {
        zend_argument_value_error(2, "has an invalid length for the selected ML-DSA level");
        RETURN_THROWS();
    }
    if (context && ZSTR_LEN(context) > 255) {
        zend_argument_value_error(5, "must not exceed 255 bytes");
        RETURN_THROWS();
    }
    if (ZSTR_LEN(signature) != signature_len) {
        RETURN_FALSE;
    }
    const uint8_t *ctx = context ? (const uint8_t *)ZSTR_VAL(context) : NULL;
    size_t ctx_len = context ? ZSTR_LEN(context) : 0;
    CBS in;
    CBS_init(&in, (const uint8_t *)ZSTR_VAL(public_key), ZSTR_LEN(public_key));
    int ok;
    if (level == 44) {
        struct MLDSA44_public_key key;
        ok = MLDSA44_parse_public_key(&key, &in) && CBS_len(&in) == 0 &&
             MLDSA44_verify(&key, (const uint8_t *)ZSTR_VAL(signature), ZSTR_LEN(signature), (const uint8_t *)ZSTR_VAL(message), ZSTR_LEN(message), ctx, ctx_len);
    } else if (level == 65) {
        struct MLDSA65_public_key key;
        ok = MLDSA65_parse_public_key(&key, &in) && CBS_len(&in) == 0 &&
             MLDSA65_verify(&key, (const uint8_t *)ZSTR_VAL(signature), ZSTR_LEN(signature), (const uint8_t *)ZSTR_VAL(message), ZSTR_LEN(message), ctx, ctx_len);
    } else {
        struct MLDSA87_public_key key;
        ok = MLDSA87_parse_public_key(&key, &in) && CBS_len(&in) == 0 &&
             MLDSA87_verify(&key, (const uint8_t *)ZSTR_VAL(signature), ZSTR_LEN(signature), (const uint8_t *)ZSTR_VAL(message), ZSTR_LEN(message), ctx, ctx_len);
    }
    RETURN_BOOL(ok);
#else
    zend_throw_exception(spl_ce_RuntimeException, "ML-DSA requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}
