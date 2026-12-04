static zend_result king_config_object_snapshot_read(
    king_cfg_t *cfg,
    zend_string *canonical_key,
    zval *return_value)
{
    if (king_config_object_read_quic_snapshot(&cfg->quic, canonical_key, return_value) == SUCCESS) {
        return SUCCESS;
    }

    if (zend_string_equals_literal(canonical_key, "tls.server_pqc_policy")) {
        ZVAL_STRING(return_value, kg_server_pqc_name(cfg->tls.server_pqc_policy));
        return SUCCESS;
    }
    if (zend_string_equals_cstr(canonical_key, "tls.verify_peer", sizeof("tls.verify_peer") - 1)) {
        ZVAL_BOOL(return_value, cfg->tls.tls_verify_peer);
        return SUCCESS;
    }

    if (zend_string_equals_cstr(canonical_key, "http2.enable", sizeof("http2.enable") - 1)) {
        ZVAL_BOOL(return_value, cfg->http2.enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "http2.max_concurrent_streams",
            sizeof("http2.max_concurrent_streams") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->http2.max_concurrent_streams);
        return SUCCESS;
    }

    if (zend_string_equals_literal(canonical_key, "tcp.server_http2_fallback")) {
        ZVAL_BOOL(return_value, cfg->tcp.server_http2_fallback);
        return SUCCESS;
    }

    if (zend_string_equals_literal(canonical_key, "tcp.server_http1_fallback")) {
        ZVAL_BOOL(return_value, cfg->tcp.server_http1_fallback);
        return SUCCESS;
    }

    if (zend_string_equals_literal(canonical_key, "tls.default_cert_file")) {
        ZVAL_STRING(return_value, cfg->tls.tls_default_cert_file);
        return SUCCESS;
    }

    if (zend_string_equals_literal(canonical_key, "tls.default_key_file")) {
        ZVAL_STRING(return_value, cfg->tls.tls_default_key_file);
        return SUCCESS;
    }

    if (zend_string_equals_literal(canonical_key, "tls.default_ca_file")) {
        ZVAL_STRING(return_value, cfg->tls.tls_default_ca_file);
        return SUCCESS;
    }

    if (zend_string_equals_cstr(canonical_key, "tcp.enable", sizeof("tcp.enable") - 1)) {
        ZVAL_BOOL(return_value, cfg->tcp.enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "tcp.tls_min_version_allowed",
            sizeof("tcp.tls_min_version_allowed") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->tcp.tls_min_version_allowed != NULL ? cfg->tcp.tls_min_version_allowed : ""
        );
        return SUCCESS;
    }

    if (zend_string_equals_cstr(canonical_key, "storage.enable", sizeof("storage.enable") - 1)) {
        ZVAL_BOOL(return_value, cfg->storage.enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "storage.default_redundancy_mode",
            sizeof("storage.default_redundancy_mode") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->storage.default_redundancy_mode != NULL
                ? cfg->storage.default_redundancy_mode
                : ""
        );
        return SUCCESS;
    }

    if (zend_string_equals_cstr(canonical_key, "cdn.enable", sizeof("cdn.enable") - 1)) {
        ZVAL_BOOL(return_value, cfg->cdn.enable);
        return SUCCESS;
    }

    if (zend_string_equals_cstr(canonical_key, "cdn.cache_mode", sizeof("cdn.cache_mode") - 1)) {
        ZVAL_STRING(return_value, cfg->cdn.cache_mode != NULL ? cfg->cdn.cache_mode : "");
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "cdn.allowed_http_methods",
            sizeof("cdn.allowed_http_methods") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->cdn.allowed_http_methods != NULL ? cfg->cdn.allowed_http_methods : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "dns.server_enable",
            sizeof("dns.server_enable") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->dns.server_enable);
        return SUCCESS;
    }

    if (zend_string_equals_cstr(canonical_key, "dns.mode", sizeof("dns.mode") - 1)) {
        ZVAL_STRING(return_value, cfg->dns.mode != NULL ? cfg->dns.mode : "");
        return SUCCESS;
    }

    if (zend_string_equals_cstr(canonical_key, "otel.enable", sizeof("otel.enable") - 1)) {
        ZVAL_BOOL(return_value, cfg->observability.enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "otel.service_name",
            sizeof("otel.service_name") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->observability.service_name != NULL ? cfg->observability.service_name : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "otel.queue_state_path",
            sizeof("otel.queue_state_path") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->observability.queue_state_path != NULL ? cfg->observability.queue_state_path : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "autoscale.provider",
            sizeof("autoscale.provider") - 1
        )
    ) {
        ZVAL_STRING(return_value, cfg->autoscale.provider != NULL ? cfg->autoscale.provider : "");
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "autoscale.max_nodes",
            sizeof("autoscale.max_nodes") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->autoscale.max_nodes);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.with_memory",
            sizeof("inference.with_memory") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->compute_ai.inference_with_memory);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.context_tokens",
            sizeof("inference.context_tokens") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_context_tokens);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.kv_page_tokens",
            sizeof("inference.kv_page_tokens") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_kv_page_tokens);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.kv_element_bytes",
            sizeof("inference.kv_element_bytes") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_kv_element_bytes);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.preferred_model_profile",
            sizeof("inference.preferred_model_profile") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_preferred_model_profile != NULL
                ? cfg->compute_ai.inference_preferred_model_profile
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.cpu_model_name",
            sizeof("inference.cpu_model_name") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_cpu_model_name != NULL
                ? cfg->compute_ai.inference_cpu_model_name
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.models",
            sizeof("inference.models") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_models != NULL
                ? cfg->compute_ai.inference_models
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.cpu_model_artifact",
            sizeof("inference.cpu_model_artifact") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_cpu_model_artifact != NULL
                ? cfg->compute_ai.inference_cpu_model_artifact
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_model_name",
            sizeof("inference.gpu_model_name") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_gpu_model_name != NULL
                ? cfg->compute_ai.inference_gpu_model_name
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_model_artifact",
            sizeof("inference.gpu_model_artifact") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_gpu_model_artifact != NULL
                ? cfg->compute_ai.inference_gpu_model_artifact
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_max_gpu_layers",
            sizeof("inference.gpu_max_gpu_layers") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_gpu_max_gpu_layers);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_vram_reserve_mb",
            sizeof("inference.gpu_vram_reserve_mb") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_gpu_vram_reserve_mb);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_min_free_vram_mb",
            sizeof("inference.gpu_min_free_vram_mb") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_gpu_min_free_vram_mb);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_allow_system_ram_offload",
            sizeof("inference.gpu_allow_system_ram_offload") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->compute_ai.inference_gpu_allow_system_ram_offload);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_system_ram_offload_max_mb",
            sizeof("inference.gpu_system_ram_offload_max_mb") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_gpu_system_ram_offload_max_mb);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_system_ram_offload_min_free_mb",
            sizeof("inference.gpu_system_ram_offload_min_free_mb") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_gpu_system_ram_offload_min_free_mb);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_thermal_sensor_path",
            sizeof("inference.gpu_thermal_sensor_path") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_gpu_thermal_sensor_path != NULL
                ? cfg->compute_ai.inference_gpu_thermal_sensor_path
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_thermal_sensor_command",
            sizeof("inference.gpu_thermal_sensor_command") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_gpu_thermal_sensor_command != NULL
                ? cfg->compute_ai.inference_gpu_thermal_sensor_command
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_thermal_max_temperature_c",
            sizeof("inference.gpu_thermal_max_temperature_c") - 1
        )
    ) {
        ZVAL_DOUBLE(return_value, cfg->compute_ai.inference_gpu_thermal_max_temperature_c);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_thermal_check_interval_sec",
            sizeof("inference.gpu_thermal_check_interval_sec") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_gpu_thermal_check_interval_sec);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_allow_unmonitored",
            sizeof("inference.gpu_allow_unmonitored") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->compute_ai.inference_gpu_allow_unmonitored);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_power_sensor_command",
            sizeof("inference.gpu_power_sensor_command") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_gpu_power_sensor_command != NULL
                ? cfg->compute_ai.inference_gpu_power_sensor_command
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_power_max_watts",
            sizeof("inference.gpu_power_max_watts") - 1
        )
    ) {
        ZVAL_DOUBLE(return_value, cfg->compute_ai.inference_gpu_power_max_watts);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_power_check_interval_sec",
            sizeof("inference.gpu_power_check_interval_sec") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_gpu_power_check_interval_sec);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.gpu_batch_prefill_experimental_enable",
            sizeof("inference.gpu_batch_prefill_experimental_enable") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->compute_ai.inference_gpu_batch_prefill_experimental_enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.cuda_numeric_compare_enable",
            sizeof("inference.cuda_numeric_compare_enable") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->compute_ai.inference_cuda_numeric_compare_enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.cuda_numeric_compare_max_values",
            sizeof("inference.cuda_numeric_compare_max_values") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_cuda_numeric_compare_max_values);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.llm_cache_enable",
            sizeof("inference.llm_cache_enable") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->compute_ai.inference_llm_cache_enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.llm_cache_path",
            sizeof("inference.llm_cache_path") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_llm_cache_path != NULL
                ? cfg->compute_ai.inference_llm_cache_path
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.llm_cache_min_free_mb",
            sizeof("inference.llm_cache_min_free_mb") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->compute_ai.inference_llm_cache_min_free_mb);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.llm_cache_fail_closed",
            sizeof("inference.llm_cache_fail_closed") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->compute_ai.inference_llm_cache_fail_closed);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.llm_cache_disk_alert_webhook",
            sizeof("inference.llm_cache_disk_alert_webhook") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_llm_cache_disk_alert_webhook != NULL
                ? cfg->compute_ai.inference_llm_cache_disk_alert_webhook
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.llm_cache_disk_alert_mcp_service",
            sizeof("inference.llm_cache_disk_alert_mcp_service") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_llm_cache_disk_alert_mcp_service != NULL
                ? cfg->compute_ai.inference_llm_cache_disk_alert_mcp_service
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "inference.llm_cache_disk_alert_mcp_method",
            sizeof("inference.llm_cache_disk_alert_mcp_method") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->compute_ai.inference_llm_cache_disk_alert_mcp_method != NULL
                ? cfg->compute_ai.inference_llm_cache_disk_alert_mcp_method
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "mcp.enable_request_caching",
            sizeof("mcp.enable_request_caching") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->mcp.mcp_enable_request_caching);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "mcp.default_request_timeout_ms",
            sizeof("mcp.default_request_timeout_ms") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->mcp.mcp_default_request_timeout_ms);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "mcp.allowed_peer_hosts",
            sizeof("mcp.allowed_peer_hosts") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->mcp.mcp_allowed_peer_hosts != NULL ? cfg->mcp.mcp_allowed_peer_hosts : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "mcp.transfer_state_path",
            sizeof("mcp.transfer_state_path") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->mcp.mcp_transfer_state_path != NULL ? cfg->mcp.mcp_transfer_state_path : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "orchestrator.enable_distributed_tracing",
            sizeof("orchestrator.enable_distributed_tracing") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->mcp.orchestrator_enable_distributed_tracing);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "orchestrator.execution_backend",
            sizeof("orchestrator.execution_backend") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->mcp.orchestrator_execution_backend != NULL
                ? cfg->mcp.orchestrator_execution_backend
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "orchestrator.worker_queue_path",
            sizeof("orchestrator.worker_queue_path") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->mcp.orchestrator_worker_queue_path != NULL
                ? cfg->mcp.orchestrator_worker_queue_path
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "orchestrator.remote_host",
            sizeof("orchestrator.remote_host") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->mcp.orchestrator_remote_host != NULL
                ? cfg->mcp.orchestrator_remote_host
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "orchestrator.remote_port",
            sizeof("orchestrator.remote_port") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->mcp.orchestrator_remote_port);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "orchestrator.state_path",
            sizeof("orchestrator.state_path") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->mcp.orchestrator_state_path != NULL ? cfg->mcp.orchestrator_state_path : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "geometry.default_vector_dimensions",
            sizeof("geometry.default_vector_dimensions") - 1
        )
    ) {
        ZVAL_LONG(return_value, cfg->semantic_geometry.default_vector_dimensions);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "geometry.calculation_precision",
            sizeof("geometry.calculation_precision") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->semantic_geometry.calculation_precision != NULL
                ? cfg->semantic_geometry.calculation_precision
                : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "smartcontract.enable",
            sizeof("smartcontract.enable") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->smart_contract.enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "smartcontract.dlt_provider",
            sizeof("smartcontract.dlt_provider") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->smart_contract.dlt_provider != NULL ? cfg->smart_contract.dlt_provider : ""
        );
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "ssh.gateway_enable",
            sizeof("ssh.gateway_enable") - 1
        )
    ) {
        ZVAL_BOOL(return_value, cfg->ssh.gateway_enable);
        return SUCCESS;
    }

    if (
        zend_string_equals_cstr(
            canonical_key,
            "ssh.gateway_auth_mode",
            sizeof("ssh.gateway_auth_mode") - 1
        )
    ) {
        ZVAL_STRING(
            return_value,
            cfg->ssh.gateway_auth_mode != NULL ? cfg->ssh.gateway_auth_mode : ""
        );
        return SUCCESS;
    }

    return FAILURE;
}
