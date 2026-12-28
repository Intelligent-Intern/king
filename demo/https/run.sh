#!/usr/bin/env bash
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
cd "$here"
umask 077
mkdir -p var
tls=$(mktemp -d "$here/var/tls.XXXXXXXX")
trap 'rm -f "$tls/localhost.key" "$tls/localhost.crt"; rmdir "$tls"' EXIT
openssl req -x509 -nodes -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 \
    -days 1 -subj /CN=localhost -addext 'subjectAltName=DNS:localhost,IP:127.0.0.1' \
    -keyout "$tls/localhost.key" -out "$tls/localhost.crt"
printf 'Try in another terminal:\ncurl --cacert "%s/localhost.crt" https://localhost:8443/hello\n' "$tls"
docker run --rm --init --user "$(id -u):$(id -g)" --cap-drop=ALL \
    --security-opt=no-new-privileges --read-only --tmpfs /tmp:rw,noexec,nosuid,size=32m \
    -p 127.0.0.1:8443:8443/tcp -p 127.0.0.1:8443:8443/udp \
    -v "$tls:/tls:ro" -v "$here/handler.php:/app/handler.php:ro" \
    -v "$here/king.ini:/etc/php/8.5/cli/conf.d/99-demo.ini:ro" \
    intelligentintern/king:v1.3.1 php /opt/king/package/bin/king-webserver \
    0.0.0.0 8443 localhost /app/handler.php
