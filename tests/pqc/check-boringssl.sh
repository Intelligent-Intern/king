#!/usr/bin/env bash
set -euo pipefail
: "${BORINGSSL_INCLUDE:?Set BORINGSSL_INCLUDE to the pinned BoringSSL include directory}"
: "${BORINGSSL_LIB:?Set BORINGSSL_LIB to the directory containing the pinned static libraries}"
: "${PQC_TEST_TMP:?Set PQC_TEST_TMP to a private writable test directory}"
mkdir -p "$PQC_TEST_TMP"
chmod 700 "$PQC_TEST_TMP"
script_dir=$(cd "$(dirname "$0")" && pwd)
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 1 \
    -subj '/CN=localhost' -keyout "$PQC_TEST_TMP/key.pem" -out "$PQC_TEST_TMP/cert.pem" >/dev/null 2>&1
cc -O2 -Wall -Wextra -Werror -I "$BORINGSSL_INCLUDE" "$script_dir/boringssl_handshake.c" \
    "$BORINGSSL_LIB/libssl.a" "$BORINGSSL_LIB/libcrypto.a" -lstdc++ -lpthread -ldl -o "$PQC_TEST_TMP/handshake"
"$PQC_TEST_TMP/handshake" "$PQC_TEST_TMP/cert.pem" "$PQC_TEST_TMP/key.pem" "$@"

if [[ $# == 0 ]]; then
    cc -O2 -Wall -Wextra -Werror -I "$BORINGSSL_INCLUDE" "$script_dir/boringssl_crypto.c" \
        "$BORINGSSL_LIB/libcrypto.a" -lstdc++ -lpthread -ldl -o "$PQC_TEST_TMP/crypto"
    "$PQC_TEST_TMP/crypto"
fi
