#ifndef KING_PQC_INDEX_H
#define KING_PQC_INDEX_H
#include "php.h"
PHP_FUNCTION(king_pqc_capabilities);
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_capabilities, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()
PHP_FUNCTION(king_pqc_xwing_available);
PHP_FUNCTION(king_pqc_xwing_keypair);
PHP_FUNCTION(king_pqc_xwing_encapsulate);
PHP_FUNCTION(king_pqc_xwing_decapsulate);
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_xwing_available, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_xwing_keypair, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_xwing_encapsulate, 0, 1, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, public_key, IS_STRING, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_xwing_decapsulate, 0, 2, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, private_key, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, ciphertext, IS_STRING, 0)
ZEND_END_ARG_INFO()
PHP_FUNCTION(king_pqc_mlkem_keypair);
PHP_FUNCTION(king_pqc_mlkem_encapsulate);
PHP_FUNCTION(king_pqc_mlkem_decapsulate);
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_mlkem_keypair, 0, 1, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, level, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_mlkem_encapsulate, 0, 2, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, level, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, public_key, IS_STRING, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_mlkem_decapsulate, 0, 3, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, level, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, private_seed, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, ciphertext, IS_STRING, 0)
ZEND_END_ARG_INFO()
PHP_FUNCTION(king_pqc_mldsa_keypair);
PHP_FUNCTION(king_pqc_mldsa_sign);
PHP_FUNCTION(king_pqc_mldsa_verify);
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_mldsa_keypair, 0, 1, IS_ARRAY, 0)
    ZEND_ARG_TYPE_INFO(0, level, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_mldsa_sign, 0, 3, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, level, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, private_seed, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, message, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, context, IS_STRING, 0, "\"\"")
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_king_pqc_mldsa_verify, 0, 4, _IS_BOOL, 0)
    ZEND_ARG_TYPE_INFO(0, level, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, public_key, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, message, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, signature, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, context, IS_STRING, 0, "\"\"")
ZEND_END_ARG_INFO()
#endif
