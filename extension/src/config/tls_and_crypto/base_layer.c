/*
 * =========================================================================
 * FILENAME:   src/config/tls_and_crypto/base_layer.c
 * PROJECT:    king
 *
 * PURPOSE:
 * Declares the shared module-global state for the TLS and crypto config
 * family. Peer verification, trust and identity material, cipher and curve
 * policy, ticket and 0-RTT settings, OCSP / ECH / CT / SNI toggles, at-
 * rest encryption, and MCP payload encryption all land in the single
 * `king_tls_and_crypto_config` snapshot.
 * =========================================================================
 */

#include "config/tls_and_crypto/base_layer.h"

kg_tls_and_crypto_config_t king_tls_and_crypto_config;

kg_server_pqc_policy kg_server_pqc_parse(const zend_string *value)
{
    if (value && zend_string_equals_literal(value, "disabled")) return KG_SERVER_PQC_DISABLED;
    if (value && zend_string_equals_literal(value, "preferred")) return KG_SERVER_PQC_PREFERRED;
    if (value && zend_string_equals_literal(value, "required")) return KG_SERVER_PQC_REQUIRED;
    return KG_SERVER_PQC_INVALID;
}

const char *kg_server_pqc_name(kg_server_pqc_policy policy)
{
    switch (policy) {
        case KG_SERVER_PQC_DISABLED: return "disabled";
        case KG_SERVER_PQC_PREFERRED: return "preferred";
        case KG_SERVER_PQC_REQUIRED: return "required";
        default: return "invalid";
    }
}
