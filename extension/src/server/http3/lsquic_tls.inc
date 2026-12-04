#if defined(KING_HTTP3_BACKEND_LSQUIC)
static int king_server_http3_lsquic_select_alpn(
    SSL *ssl,
    const unsigned char **out,
    unsigned char *outlen,
    const unsigned char *in,
    unsigned int inlen,
    void *arg
)
{
    static const unsigned char supported[] = { 2, 'h', '3' };
    int rc;

    (void) ssl;
    (void) arg;

    rc = SSL_select_next_proto(
        (unsigned char **) out,
        outlen,
        in,
        inlen,
        supported,
        sizeof(supported)
    );

    return rc == OPENSSL_NPN_NEGOTIATED
        ? SSL_TLSEXT_ERR_OK
        : SSL_TLSEXT_ERR_ALERT_FATAL;
}

/* Only classical curve names belong in tls.curves. The hybrid group is
 * controlled exclusively by the PQC policy, including when it is disabled. */
static bool king_tls_classical_groups_valid(const char *list)
{
    if (!list || !*list) return false;
    const char *group = list;
    for (;;) {
        const char *end = strchr(group, ':');
        size_t len = end ? (size_t)(end - group) : strlen(group);
        const char *const classical[] = {
            "X25519", "P-256", "P-384", "P-521", "prime256v1", "secp256r1", "secp384r1", "secp521r1"
        };
        bool valid = false;
        for (size_t i = 0; i < sizeof(classical)/sizeof(classical[0]); ++i) {
            if (strlen(classical[i]) == len && memcmp(group, classical[i], len) == 0) {
                valid = true;
                break;
            }
        }
        if (!valid) return false;
        if (!end) return true;
        group = end + 1;
    }
}

static bool king_tls_configure_server(SSL_CTX *ctx, const king_server_http3_options_t *options)
{
    kg_server_pqc_policy policy = options->pqc_policy;
    if (policy == KG_SERVER_PQC_INVALID || king_tls_and_crypto_config.server_pqc_policy == KG_SERVER_PQC_INVALID ||
        (king_tls_and_crypto_config.server_pqc_policy == KG_SERVER_PQC_REQUIRED && policy != KG_SERVER_PQC_REQUIRED)) {
        king_set_error("Invalid server PQC configuration. Check king.tls_server_pqc_policy.");
        return false;
    }
    if (!SSL_CTX_set_min_proto_version(ctx, TLS1_3_VERSION) ||
        !SSL_CTX_set_max_proto_version(ctx, TLS1_3_VERSION)) {
        king_set_error("The server TLS provider cannot enforce TLS 1.3.");
        return false;
    }
    const char *classical = options->classical_groups;
    if (policy != KG_SERVER_PQC_REQUIRED && !king_tls_classical_groups_valid(classical)) {
        king_set_error("tls.curves must contain a colon-separated list of supported classical groups.");
        return false;
    }
    const char *groups = classical;
    zend_string *preferred = NULL;
#if defined(OPENSSL_IS_BORINGSSL) && defined(SSL_GROUP_X25519_MLKEM768)
    if (policy == KG_SERVER_PQC_REQUIRED) {
        groups = "X25519MLKEM768";
        /* No PSK (including older tickets), no early data; every accepted
         * connection must complete fresh key agreement and authentication. */
        SSL_CTX_set_options(ctx, SSL_OP_NO_TICKET);
        SSL_CTX_set_session_cache_mode(ctx, SSL_SESS_CACHE_OFF);
        if (!SSL_CTX_set_num_tickets(ctx, 0)) {
            king_set_error("Cannot enforce the required server ticket policy.");
            return false;
        }
    } else if (policy == KG_SERVER_PQC_PREFERRED) {
        preferred = strpprintf(0, "X25519MLKEM768:%s", classical);
        groups = ZSTR_VAL(preferred);
        SSL_CTX_set_options(ctx, SSL_OP_CIPHER_SERVER_PREFERENCE);
    }
#else
    if (policy == KG_SERVER_PQC_REQUIRED) {
        king_set_error("Required server PQC needs a provider supporting X25519MLKEM768.");
        return false;
    }
#endif
#ifdef OPENSSL_IS_BORINGSSL
    SSL_CTX_set_early_data_enabled(ctx, 0);
#endif
    int applied = SSL_CTX_set1_groups_list(ctx, groups);
    if (preferred) zend_string_release(preferred);
    if (!applied) king_set_error("The TLS provider rejected the configured server key exchange groups.");
    return applied == 1;
}

static SSL_CTX *king_server_http3_lsquic_create_ssl_ctx(
    const king_server_http3_options_t *options,
    const char *function_name
)
{
    SSL_CTX *ctx = SSL_CTX_new(TLS_method());

    if (ctx == NULL) {
        king_server_local_set_errorf(
            "%s() failed to allocate the LSQUIC TLS server context.",
            function_name
        );
        return NULL;
    }

    if (!king_tls_configure_server(ctx, options)) {
        SSL_CTX_free(ctx);
        return NULL;
    }
    if (king_server_metrics_enabled()) {
#if defined(OPENSSL_IS_BORINGSSL) && defined(SSL_GROUP_X25519_MLKEM768)
        king_tls_install_metrics(ctx, options->pqc_policy);
        king_server_metric("king.server.tls.hybrid_available", KING_METRIC_TYPE_GAUGE, 1);
#else
        king_server_metric("king.server.tls.hybrid_available", KING_METRIC_TYPE_GAUGE, 0);
#endif
    }
    SSL_CTX_set_alpn_select_cb(ctx, king_server_http3_lsquic_select_alpn, NULL);

    if (SSL_CTX_use_certificate_chain_file(ctx, options->tls_default_cert_file) != 1) {
        king_server_local_set_errorf(
            "%s() failed to load the LSQUIC HTTP/3 certificate '%s'.",
            function_name,
            options->tls_default_cert_file
        );
        SSL_CTX_free(ctx);
        return NULL;
    }

    if (SSL_CTX_use_PrivateKey_file(ctx, options->tls_default_key_file, SSL_FILETYPE_PEM) != 1) {
        king_server_local_set_errorf(
            "%s() failed to load the LSQUIC HTTP/3 key '%s'.",
            function_name,
            options->tls_default_key_file
        );
        SSL_CTX_free(ctx);
        return NULL;
    }

    if (SSL_CTX_check_private_key(ctx) != 1) {
        king_server_local_set_errorf(
            "%s() received an LSQUIC HTTP/3 certificate/key pair that does not match.",
            function_name
        );
        SSL_CTX_free(ctx);
        return NULL;
    }

    return ctx;
}

static SSL_CTX *king_server_http3_lsquic_lookup_cert(
    void *cert_lu_ctx,
    const struct sockaddr *local,
    const char *sni
)
{
    king_server_http3_runtime_t *runtime = (king_server_http3_runtime_t *) cert_lu_ctx;

    (void) local;
    (void) sni;

    return runtime != NULL ? runtime->lsquic_ssl_ctx : NULL;
}

static SSL_CTX *king_server_http3_lsquic_get_ssl_ctx(
    void *peer_ctx,
    const struct sockaddr *local
)
{
    king_server_http3_runtime_t *runtime = (king_server_http3_runtime_t *) peer_ctx;

    (void) local;

    return runtime != NULL ? runtime->lsquic_ssl_ctx : NULL;
}

#endif
