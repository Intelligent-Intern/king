/* The registry keys by metric name. Dimensions in names must come only
 * from local policy or negotiated, provider-defined protocol identifiers. */
static bool king_server_metrics_enabled(void)
{
    return king_open_telemetry_config.enable && king_open_telemetry_config.metrics_enable;
}

static void king_server_metric(const char *name, king_metric_type_t type, double value)
{
    king_telemetry_record_metric_internal(name, type, value, NULL);
}

static void king_listener_metrics(king_listener_poll *p)
{
#ifdef KING_ADAPTIVE_POLL
    if (!king_server_metrics_enabled()) return;
    if (p->promotions) king_server_metric("king.server.poll.contexts", KING_METRIC_TYPE_COUNTER, p->promotions);
    if (p->pauses) king_server_metric("king.server.poll.pauses", KING_METRIC_TYPE_COUNTER, p->pauses);
    if (p->failures) king_server_metric("king.server.poll.fallbacks", KING_METRIC_TYPE_COUNTER, p->failures);
    if (p->additions) king_server_metric("king.server.poll.registrations", KING_METRIC_TYPE_COUNTER, p->additions);
    p->promotions = p->pauses = p->failures = p->additions = 0;
#else
    (void)p;
#endif
}

#if defined(OPENSSL_IS_BORINGSSL) && defined(SSL_GROUP_X25519_MLKEM768)
/* CertificateVerify is sent before the peer confirms the handshake. Track
 * the actual signature separately from completed and resumed connections. */
static void king_tls_metric_message(int outgoing, int version, int type,
    const void *buf, size_t len, SSL *ssl, void *policy)
{
    (void)version;
    const unsigned char *msg = buf;
    if (!outgoing || type != SSL3_RT_HANDSHAKE || len < 8 || msg[0] != SSL3_MT_CERTIFICATE_VERIFY) return;
    uint16_t scheme = ((unsigned)msg[4] << 8) | msg[5];
    const char *auth = SSL_get_signature_algorithm_name(scheme, 1);
    char key[128];
    snprintf(key, sizeof(key), "king.server.tls.%s.%s.certificate_verify.%s",
        SSL_is_quic(ssl) ? "quic" : "tcp", (const char *)policy, auth ? auth : "unknown");
    king_server_metric(key, KING_METRIC_TYPE_COUNTER, 1);
}

static void king_tls_metric_info(const SSL *ssl, int event, int value, kg_server_pqc_policy policy)
{
    if (event != SSL_CB_HANDSHAKE_DONE && !(event & SSL_CB_ALERT)) return;
    const char *transport = SSL_is_quic(ssl) ? "quic" : "tcp";
    const char *name = kg_server_pqc_name(policy);
    char key[128];
    if ((event & SSL_CB_ALERT) && (value >> 8) == SSL3_AL_FATAL && SSL_in_init(ssl)) {
        snprintf(key, sizeof(key), "king.server.tls.%s.%s.handshake_fatal_alert", transport, name);
        king_server_metric(key, KING_METRIC_TYPE_COUNTER, 1);
    }
    if (event != SSL_CB_HANDSHAKE_DONE) return;
    uint16_t group = SSL_get_group_id(ssl);
    const char *group_name = SSL_get_group_name(group);
    snprintf(key, sizeof(key), "king.server.tls.%s.%s.%s.%s", transport, name,
        group_name ? group_name : "unknown", SSL_session_reused(ssl) ? "resumption_psk" : "full");
    king_server_metric(key, KING_METRIC_TYPE_COUNTER, 1);
    if (policy == KG_SERVER_PQC_PREFERRED && group && group != SSL_GROUP_X25519_MLKEM768) {
        snprintf(key, sizeof(key), "king.server.tls.%s.preferred.classical_fallback", transport);
        king_server_metric(key, KING_METRIC_TYPE_COUNTER, 1);
    }
}

/* The TLS info callback has no userdata parameter. Choose it on the
 * listener context without touching LSQUIC's SSL per-connection storage. */
static void king_tls_metric_disabled(const SSL *s, int e, int v)
{ king_tls_metric_info(s, e, v, KG_SERVER_PQC_DISABLED); }
static void king_tls_metric_preferred(const SSL *s, int e, int v)
{ king_tls_metric_info(s, e, v, KG_SERVER_PQC_PREFERRED); }
static void king_tls_metric_required(const SSL *s, int e, int v)
{ king_tls_metric_info(s, e, v, KG_SERVER_PQC_REQUIRED); }

static void king_tls_install_metrics(SSL_CTX *ctx, kg_server_pqc_policy policy)
{
    SSL_CTX_set_msg_callback_arg(ctx, (void *)kg_server_pqc_name(policy));
    SSL_CTX_set_msg_callback(ctx, king_tls_metric_message);
    SSL_CTX_set_info_callback(ctx, policy == KG_SERVER_PQC_REQUIRED ? king_tls_metric_required :
        policy == KG_SERVER_PQC_PREFERRED ? king_tls_metric_preferred : king_tls_metric_disabled);
}
#endif
