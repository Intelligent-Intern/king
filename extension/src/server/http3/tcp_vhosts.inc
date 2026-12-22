/* A listener owns its certificate contexts. Names come from local configuration,
 * never from a path supplied by a client. No wildcards or implicit aliases. */
static bool king_tcp_dns_name(zend_string *name)
{
    size_t n = name ? ZSTR_LEN(name) : 0, label = 0;
    if (!n || n > 253) return false;
    const char *s = ZSTR_VAL(name);
    for (size_t i = 0; i < n; ++i) {
        char c = s[i];
        if (c == '.') {
            if (!label || s[i - 1] == '-') return false;
            label = 0;
            continue;
        }
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            !(c >= '0' && c <= '9') && !(c == '-' && label)) return false;
        if (++label > 63) return false;
    }
    return label && s[n - 1] != '-';
}

static int king_tcp_sni(SSL *ssl, int *alert, void *arg)
{
    king_tcp_server *server = arg;
    const char *name = SSL_get_servername(ssl, TLSEXT_NAMETYPE_host_name);
    SSL_CTX *ctx = NULL;
    if (name && !strcasecmp(name, ZSTR_VAL(server->name))) ctx = server->ctx;
    for (unsigned i = 0; name && !ctx && i < server->host_count; ++i) {
        if (!strcasecmp(name, ZSTR_VAL(server->hosts[i].name))) ctx = server->hosts[i].ctx;
    }
    if (!ctx) {
        *alert = SSL_AD_UNRECOGNIZED_NAME;
        return SSL_TLSEXT_ERR_ALERT_FATAL;
    }
    if (!SSL_set_SSL_CTX(ssl, ctx)) {
        *alert = SSL_AD_INTERNAL_ERROR;
        return SSL_TLSEXT_ERR_ALERT_FATAL;
    }
    return SSL_TLSEXT_ERR_OK;
}

static bool king_tcp_cert_matches(SSL_CTX *ctx, zend_string *name)
{
    X509 *leaf = SSL_CTX_get0_certificate(ctx);
    return leaf && X509_cmp_current_time(X509_get0_notBefore(leaf)) < 0 &&
        X509_cmp_current_time(X509_get0_notAfter(leaf)) > 0 && X509_check_host(leaf, ZSTR_VAL(name), ZSTR_LEN(name),
                                   X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS, NULL) == 1;
}

static bool king_tcp_configure_hosts(king_tcp_server *server, const king_server_http3_options_t *o,
                                     HashTable *hosts)
{
    if (!hosts || !zend_hash_num_elements(hosts)) return true;
    if (zend_hash_num_elements(hosts) > 128 || !king_tcp_dns_name(server->name) ||
        !king_tcp_cert_matches(server->ctx, server->name)) {
        king_set_error("TCP virtual hosts require a valid primary name and certificate and at most 128 aliases.");
        return false;
    }
    server->hosts = ecalloc(zend_hash_num_elements(hosts), sizeof(*server->hosts));
    zend_string *name;
    zval *pair;
    ZEND_HASH_FOREACH_STR_KEY_VAL(hosts, name, pair) {
        if (!king_tcp_dns_name(name) || zend_string_equals_ci(name, server->name)) goto invalid;
        for (unsigned i = 0; i < server->host_count; ++i)
            if (zend_string_equals_ci(name, server->hosts[i].name)) goto invalid;
        SSL_CTX *ctx = server->ctx;
        if (Z_TYPE_P(pair) != IS_NULL) {
            if (Z_TYPE_P(pair) != IS_ARRAY || zend_hash_num_elements(Z_ARRVAL_P(pair)) != 2) goto invalid;
            zval *cert = zend_hash_str_find(Z_ARRVAL_P(pair), ZEND_STRL("cert"));
            zval *key = zend_hash_str_find(Z_ARRVAL_P(pair), ZEND_STRL("key"));
            if (!cert || !key || Z_TYPE_P(cert) != IS_STRING || Z_TYPE_P(key) != IS_STRING ||
                !Z_STRLEN_P(cert) || !Z_STRLEN_P(key) || Z_STRLEN_P(cert) != strlen(Z_STRVAL_P(cert)) ||
                Z_STRLEN_P(key) != strlen(Z_STRVAL_P(key))) goto invalid;
            if (php_check_open_basedir(Z_STRVAL_P(cert)) || php_check_open_basedir(Z_STRVAL_P(key))) goto invalid;
            king_server_http3_options_t local = *o;
            local.tls_default_cert_file = Z_STRVAL_P(cert);
            local.tls_default_key_file = Z_STRVAL_P(key);
            ctx = king_server_http3_lsquic_create_ssl_ctx(&local, "King TCP virtual host");
            if (!ctx) return false;
            SSL_CTX_set_alpn_select_cb(ctx, king_tcp_alpn, server);
        }
        server->hosts[server->host_count++] = (king_tcp_host){zend_string_copy(name), ctx};
        if (!king_tcp_cert_matches(ctx, name)) goto invalid;
    } ZEND_HASH_FOREACH_END();
    SSL_CTX_set_tlsext_servername_callback(server->ctx, king_tcp_sni);
    SSL_CTX_set_tlsext_servername_arg(server->ctx, server);
    return true;
invalid:
    king_set_error("Invalid TCP virtual host, duplicate name or mismatched certificate.");
    return false;
}
