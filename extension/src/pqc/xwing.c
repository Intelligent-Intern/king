/* X-Wing delegates all cryptography to the configured BoringSSL provider. */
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
#include <openssl/xwing.h>
#define KING_XWING_AVAILABLE 1
#else
#define KING_XWING_AVAILABLE 0
#endif

PHP_FUNCTION(king_pqc_capabilities)
{
    ZEND_PARSE_PARAMETERS_NONE();
    array_init(return_value);
    add_assoc_string(return_value, "provider", KING_XWING_AVAILABLE ? "boringssl" : "unavailable");
    add_assoc_bool(return_value, "xwing", KING_XWING_AVAILABLE);
    add_assoc_bool(return_value, "mlkem768", KING_XWING_AVAILABLE);
    add_assoc_bool(return_value, "mlkem1024", KING_XWING_AVAILABLE);
    add_assoc_bool(return_value, "mldsa44", KING_XWING_AVAILABLE);
    add_assoc_bool(return_value, "mldsa65", KING_XWING_AVAILABLE);
    add_assoc_bool(return_value, "mldsa87", KING_XWING_AVAILABLE);
}

PHP_FUNCTION(king_pqc_xwing_available)
{
    ZEND_PARSE_PARAMETERS_NONE();
    RETURN_BOOL(KING_XWING_AVAILABLE);
}

PHP_FUNCTION(king_pqc_xwing_keypair)
{
    ZEND_PARSE_PARAMETERS_NONE();
#if KING_XWING_AVAILABLE
    struct XWING_private_key private_key;
    uint8_t public_key[XWING_PUBLIC_KEY_BYTES];
    uint8_t *encoded = NULL;
    size_t encoded_len = 0;
    CBB cbb;
    int initialized = CBB_init(&cbb, XWING_PRIVATE_KEY_BYTES);
    int ok = initialized && XWING_generate_key(public_key, &private_key) &&
             XWING_marshal_private_key(&cbb, &private_key) && CBB_finish(&cbb, &encoded, &encoded_len) &&
             encoded_len == XWING_PRIVATE_KEY_BYTES;
    OPENSSL_cleanse(&private_key, sizeof(private_key));
    if (initialized) CBB_cleanup(&cbb);
    if (!ok) {
        if (encoded) { OPENSSL_cleanse(encoded, encoded_len); OPENSSL_free(encoded); }
        zend_throw_exception(spl_ce_RuntimeException, "X-Wing key generation failed", 0);
        RETURN_THROWS();
    }
    array_init(return_value);
    add_assoc_stringl(return_value, "public_key", (const char *)public_key, sizeof(public_key));
    add_assoc_stringl(return_value, "private_key", (const char *)encoded, encoded_len);
    OPENSSL_cleanse(encoded, encoded_len);
    OPENSSL_free(encoded);
#else
    zend_throw_exception(spl_ce_RuntimeException, "X-Wing requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}

PHP_FUNCTION(king_pqc_xwing_encapsulate)
{
    zend_string *public_key;
    ZEND_PARSE_PARAMETERS_START(1, 1) Z_PARAM_STR(public_key) ZEND_PARSE_PARAMETERS_END();
#if KING_XWING_AVAILABLE
    if (ZSTR_LEN(public_key) != XWING_PUBLIC_KEY_BYTES) {
        zend_argument_value_error(1, "must be an encoded X-Wing public key of exactly %d bytes", XWING_PUBLIC_KEY_BYTES);
        RETURN_THROWS();
    }
    uint8_t ciphertext[XWING_CIPHERTEXT_BYTES], secret[XWING_SHARED_SECRET_BYTES];
    if (!XWING_encap(ciphertext, secret, (const uint8_t *)ZSTR_VAL(public_key))) {
        OPENSSL_cleanse(secret, sizeof(secret));
        zend_throw_exception(spl_ce_RuntimeException, "Invalid X-Wing public key or encapsulation failure", 0);
        RETURN_THROWS();
    }
    array_init(return_value);
    add_assoc_stringl(return_value, "ciphertext", (const char *)ciphertext, sizeof(ciphertext));
    add_assoc_stringl(return_value, "shared_secret", (const char *)secret, sizeof(secret));
    OPENSSL_cleanse(secret, sizeof(secret));
#else
    zend_throw_exception(spl_ce_RuntimeException, "X-Wing requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}

PHP_FUNCTION(king_pqc_xwing_decapsulate)
{
    zend_string *private_encoded, *ciphertext;
    ZEND_PARSE_PARAMETERS_START(2, 2) Z_PARAM_STR(private_encoded) Z_PARAM_STR(ciphertext) ZEND_PARSE_PARAMETERS_END();
#if KING_XWING_AVAILABLE
    if (ZSTR_LEN(private_encoded) != XWING_PRIVATE_KEY_BYTES) {
        zend_argument_value_error(1, "must be an encoded X-Wing private key of exactly %d bytes", XWING_PRIVATE_KEY_BYTES);
        RETURN_THROWS();
    }
    if (ZSTR_LEN(ciphertext) != XWING_CIPHERTEXT_BYTES) {
        zend_argument_value_error(2, "must be an X-Wing ciphertext of exactly %d bytes", XWING_CIPHERTEXT_BYTES);
        RETURN_THROWS();
    }
    struct XWING_private_key private_key;
    uint8_t secret[XWING_SHARED_SECRET_BYTES];
    CBS in;
    CBS_init(&in, (const uint8_t *)ZSTR_VAL(private_encoded), ZSTR_LEN(private_encoded));
    int ok = XWING_parse_private_key(&private_key, &in) && CBS_len(&in) == 0 &&
             XWING_decap(secret, (const uint8_t *)ZSTR_VAL(ciphertext), &private_key);
    OPENSSL_cleanse(&private_key, sizeof(private_key));
    if (!ok) {
        OPENSSL_cleanse(secret, sizeof(secret));
        zend_throw_exception(spl_ce_RuntimeException, "X-Wing decapsulation failed", 0);
        RETURN_THROWS();
    }
    RETVAL_STRINGL((const char *)secret, sizeof(secret));
    OPENSSL_cleanse(secret, sizeof(secret));
#else
    zend_throw_exception(spl_ce_RuntimeException, "X-Wing requires a BoringSSL-enabled King build", 0);
    RETURN_THROWS();
#endif
}
