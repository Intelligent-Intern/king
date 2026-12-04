set -euo pipefail
root=$1
out=$2
cd "$out"
openssl req -new -x509 -nodes -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -days 1 -subj /CN=localhost -addext subjectAltName=DNS:localhost -keyout ephemeral.key -out cert.pem 2>/dev/null
trap 'rm -f ephemeral.key' EXIT
cat > native.ini <<EOF
extension_dir="$out/tools/usr/lib/php/20240924"
extension=pdo
extension=mysqlnd
extension=pdo_mysql
extension="$root/extension/modules/king.so"
king.cluster_workers=4
king.tls_default_cert_file="$out/cert.pem"
king.tls_default_key_file="$out/ephemeral.key"
king.tcp_server_http2_fallback=1
king.tcp_server_http1_fallback=1
king.tls_server_pqc_policy=preferred
EOF
cat > native-handler.php <<'PHP'
<?php
require __DIR__.'/chirps.php';
$db = new PDO('mysql:host=127.0.0.1;port=41833;dbname=chirper;charset=utf8mb4','bench','bench-local-test',
              [PDO::ATTR_DEFAULT_FETCH_MODE=>PDO::FETCH_ASSOC, PDO::ATTR_ERRMODE=>PDO::ERRMODE_EXCEPTION]);
$small = str_repeat('K', 64);
$large = str_repeat('L', 16384);
return static function (array $request) use ($db, $small, $large): array {
    return match ($request['uri']) {
        '/small' => ['body'=>$small],
        '/large' => ['body'=>$large],
        default => chirps($db, $request['uri'], 41834),
    };
};
PHP
PHPRC="$out/native.ini" PHP_INI_SCAN_DIR="" taskset -c 8 tools/usr/bin/php8.4 "$root/bin/king-webserver" 127.0.0.1 41834 localhost "$out/native-handler.php" >native-server.log 2>&1 &
srv=$!
trap 'kill "$srv" 2>/dev/null || true; wait "$srv" || true; rm -f ephemeral.key' EXIT
for n in {1..50}; do if rg -q READY native-server.log; then break; fi; sleep .1; done
python3 -u native.py
