#!/usr/bin/env bash
# Uses an isolated disposable database, never an existing service or database.
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
container=
cleanup() {
  if [[ -n $container ]]; then docker rm -fv "$container" >/dev/null; fi
  rm -rf -- "$work"
}
trap cleanup EXIT
export PGPASSWORD
PGPASSWORD=$(openssl rand -hex 24)
export POSTGRES_PASSWORD="$PGPASSWORD"
container=$(docker run --rm -d -e POSTGRES_PASSWORD -p 127.0.0.1::5432 postgres:16-alpine)
PGPORT=$(docker port "$container" 5432/tcp | cut -d: -f2)
export PGHOST=127.0.0.1 PGPORT PGUSER=postgres PGDATABASE=postgres
for attempt in {1..100}; do
  if psql -X -Atqc 'SELECT 1' >/dev/null 2>&1; then break; fi
  sleep .1
done
psql -X -v ON_ERROR_STOP=1 -qf userland/bucket-watch/schema.sql
export KING_TEST_STORE="$work/storage"
mkdir "$KING_TEST_STORE"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 1 \
    -subj /CN=localhost -addext subjectAltName=DNS:localhost -keyout "$work/key.pem" -out "$work/cert.pem" 2>/dev/null
export PHPRC="$work/php.ini" PHP_INI_SCAN_DIR=
cat > "$PHPRC" <<INI
extension="$PWD/extension/modules/king.so"
extension=pgsql
king.cluster_workers=2
king.security_allow_config_override=1
king.tls_default_cert_file="$work/cert.pem"
king.tls_default_key_file="$work/key.pem"
king.tcp_server_http1_fallback=1
INI
"${KING_TEST_AIOQUIC_PYTHON:-python3}" -B tests/realtime/bucket_peer.py "$work"
