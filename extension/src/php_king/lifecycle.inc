/*
 * Extension lifecycle hooks for php_king. Wires MINIT/MSHUTDOWN/RINIT/
 * RSHUTDOWN/MINFO across the module bootstrap, registry setup and per-request
 * runtime teardown paths.
 */

PHP_MINIT_FUNCTION(king)
{
#if PHP_VERSION_ID >= 80200
    zend_function *pqc_decapsulate = zend_hash_str_find_ptr(CG(function_table),
        "king_pqc_xwing_decapsulate", sizeof("king_pqc_xwing_decapsulate") - 1);
    if (pqc_decapsulate == NULL || zend_add_parameter_attribute(pqc_decapsulate, 0,
            ZSTR_KNOWN(ZEND_STR_SENSITIVEPARAMETER), 0) == NULL) {
        return FAILURE;
    }
    zend_function *mlkem_decapsulate = zend_hash_str_find_ptr(CG(function_table),
        "king_pqc_mlkem_decapsulate", sizeof("king_pqc_mlkem_decapsulate") - 1);
    if (mlkem_decapsulate == NULL || zend_add_parameter_attribute(mlkem_decapsulate, 1,
            ZSTR_KNOWN(ZEND_STR_SENSITIVEPARAMETER), 0) == NULL) {
        return FAILURE;
    }
    zend_function *mldsa_sign = zend_hash_str_find_ptr(CG(function_table),
        "king_pqc_mldsa_sign", sizeof("king_pqc_mldsa_sign") - 1);
    if (mldsa_sign == NULL || zend_add_parameter_attribute(mldsa_sign, 1,
            ZSTR_KNOWN(ZEND_STR_SENSITIVEPARAMETER), 0) == NULL) {
        return FAILURE;
    }
#endif
    if (king_http3_listener_register(module_number) == FAILURE) {
        return FAILURE;
    }
    if (king_init_modules(type, module_number) != SUCCESS) {
        php_error_docref(NULL, E_WARNING, "king_init_modules failed during MINIT");
        return FAILURE;
    }

    if (king_proto_registry_minit() != SUCCESS) {
        php_error_docref(NULL, E_WARNING, "king_proto_registry_minit failed during MINIT");
        return FAILURE;
    }
    if (king_semantic_dns_registry_minit() != SUCCESS) {
        php_error_docref(NULL, E_WARNING, "king_semantic_dns_registry_minit failed during MINIT");
        king_proto_registry_mshutdown();
        return FAILURE;
    }
    if (king_cdn_cache_registry_minit() != SUCCESS) {
        php_error_docref(NULL, E_WARNING, "king_cdn_cache_registry_minit failed during MINIT");
        king_semantic_dns_registry_mshutdown();
        king_proto_registry_mshutdown();
        return FAILURE;
    }

    if (king_iibin_minit() != SUCCESS) {
        php_error_docref(NULL, E_WARNING, "king_iibin_minit failed during MINIT");
        king_cdn_cache_registry_mshutdown();
        king_semantic_dns_registry_mshutdown();
        king_proto_registry_mshutdown();
        return FAILURE;
    }

    king_register_resource_types(module_number);
    king_rtp_minit(module_number);

    king_register_php_classes_and_handlers();

    return SUCCESS;
}

PHP_MSHUTDOWN_FUNCTION(king)
{
    king_xslt_shutdown_system();
    king_http1_pool_module_shutdown();
    king_http2_pool_module_shutdown();
    king_object_store_shutdown_system();
    king_semantic_dns_shutdown_system();
    king_shutdown_modules(type, module_number);
    king_cdn_cache_registry_mshutdown();
    king_semantic_dns_registry_mshutdown();
    king_proto_registry_mshutdown();
    return SUCCESS;
}

PHP_RINIT_FUNCTION(king)
{
    king_last_error[0] = '\0';
    return king_request_init(type, module_number);
}

PHP_RSHUTDOWN_FUNCTION(king)
{
    king_object_store_request_shutdown();
    king_semantic_dns_request_shutdown();
    king_http_async_request_shutdown();
    king_http1_pool_request_shutdown();
    king_http2_pool_request_shutdown();
    return king_request_shutdown(type, module_number);
}

PHP_MINFO_FUNCTION(king)
{
    php_info_print_table_start();
    php_info_print_table_header(2, "King support", "enabled");
    php_info_print_table_row(2, "Version", PHP_KING_VERSION);
    php_info_print_table_row(2, "Build", "v1 (runtime-loaded QUIC)");
#if defined(KING_HTTP3_BACKEND_LSQUIC)
    php_info_print_table_row(2, "QUIC backend", "runtime-loaded LSQUIC");
#else
    php_info_print_table_row(2, "QUIC backend", "not built (LSQUIC required)");
#endif
#ifdef KING_SERVER_NGHTTP2
    php_info_print_table_row(2, "Native TCP HTTP/2", "enabled");
#else
    php_info_print_table_row(2, "Native TCP HTTP/2", "unavailable");
#endif
#ifdef KING_SERVER_HTTP_PARSER
    php_info_print_table_row(2, "Native TCP HTTP/1.1", "enabled");
#else
    php_info_print_table_row(2, "Native TCP HTTP/1.1", "unavailable");
#endif
    php_info_print_table_row(2, "Active runtimes", king_get_active_runtime_summary());
    php_info_print_table_row(2, "Stubbed API groups", king_get_stubbed_api_summary());
    php_info_print_table_end();
    DISPLAY_INI_ENTRIES();
}
