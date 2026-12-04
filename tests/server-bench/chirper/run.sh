#!/usr/bin/env bash
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
: "${KING_LSQUIC_LIBRARY:?absolute path to the locked King provider}"
: "${RUST_BIN:?absolute path to the release-built Chirper Laravel Rust executable}"
: "${CLIENT_BIN:?absolute path to the compiled server-bench client}"
phpbin=$(realpath "$(command -v "${PHP_BIN:-php8.4}")")
wrkbin=$(realpath "$(command -v "${WRK_BIN:-wrk}")")
extension_dir=$("$phpbin" -n -r 'echo ini_get("extension_dir");')
out=$(mktemp -d "${TMPDIR:-/tmp}/king-chirper.XXXXXXXX")
echo "Raw results directory: $out"
cd "$out"
cp "$here"/{measure.py,stats.lua,preflight.py,chirps.php,king.php,native.py,native.sh} .
mkdir -p tools/usr/bin tools/usr/lib/php
ln -s "$phpbin" tools/usr/bin/php8.4
ln -s "$wrkbin" tools/usr/bin/wrk
ln -s "${PDO_EXT_DIR:-$extension_dir}" tools/usr/lib/php/20240924
ln -s "$CLIENT_BIN" client
python3 - <<'CHECK_PORTS'
import socket
for port in range(41831, 41835):
    for kind in (socket.SOCK_STREAM, socket.SOCK_DGRAM):
        with socket.socket(type=kind) as sock:
            sock.bind(('127.0.0.1', port))
CHECK_PORTS
# All credentials below are local fixtures for the temporary container.
export DB_CONNECTION=mysql DB_HOST=127.0.0.1 DB_PORT=41833 DB_DATABASE=chirper
export DB_USERNAME=bench DB_PASSWORD=bench-local-test DB_MAX_CONNECTIONS=20
export DATABASE_URL="mysql://$DB_USERNAME:$DB_PASSWORD@$DB_HOST:$DB_PORT/$DB_DATABASE"
export APP_ENV=production APP_DEBUG=false APP_URL=http://127.0.0.1:41832
export APP_KEY=base64:AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=
export LOG_CHANNEL=stderr LOG_LEVEL=warning
bin="$RUST_BIN"
container=$(docker run --rm -d --cpuset-cpus 14,16,17,18 \
    --tmpfs /var/lib/mysql:rw,size=768m -p 127.0.0.1:41833:3306 \
    -e MYSQL_DATABASE=chirper -e MYSQL_USER=bench -e MYSQL_PASSWORD=bench-local-test \
    -e MYSQL_RANDOM_ROOT_PASSWORD=yes \
    mysql@sha256:dda33f32f0a2dce4cdbf3ffc3ea4db2a99d8f3fa4f22ad41986995f5b9fa46e5 \
    --mysqlx=0 --innodb-buffer-pool-size=96M)
pids=()
cleanup() {
    for child in "${pids[@]}"; do
        kill "$child" 2>/dev/null || true
    done
    docker stop "$container" >/dev/null
}
trap cleanup EXIT
for attempt in {1..100}; do
    if docker exec "$container" mysql -ubench -pbench-local-test chirper -NBe 'select 1' >/dev/null 2>&1; then
        break
    fi
    sleep .4
done
"$bin" migrate --force
taskset -c 8 "$bin" serve --host 127.0.0.1 --port 41832 >rust-server.log 2>&1 &
pids+=("$!")
echo "$!" >rust.pid

php=(tools/usr/bin/php8.4 -n -d "extension_dir=$out/tools/usr/lib/php/20240924"
    -d extension=pdo -d extension=mysqlnd -d extension=pdo_mysql
    -d "extension=$root/extension/modules/king.so" -d king.security_allow_config_override=1)
export KING_HTTP1_ENABLE_REUSEPORT=1
taskset -c 8 "${php[@]}" king.php 41831 >king-server.log 2>&1 &
pids+=("$!")
echo "$!" >king.pid
sleep 1
python3 preflight.py
python3 -u measure.py

for worker in 1 2 3; do
    taskset -c 8 "${php[@]}" king.php 41831 >>king-server.log 2>&1 &
    pids+=("$!")
done
sleep .3
python3 - "${pids[@]:2}" <<'PYTHON'
import json
import sys
from pathlib import Path
from measure import measure

workers = list(map(int, sys.argv[1:]))
case = ('king', '/api/v1/chirps', 'close')
measure(case, 32, 2, workers)
rows = [measure(case, 32, 12, workers) for _ in range(3)]
Path('workers4.json').write_text(json.dumps(rows, indent=2))
PYTHON
bash "$out/native.sh" "$root" "$out"
