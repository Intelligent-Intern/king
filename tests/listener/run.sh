#!/usr/bin/env bash
# Build test modules separately from King. Neither is installed or loaded by the server.
set -euo pipefail
cd "$(dirname "$0")/../.."
php_bin=${PHP_BIN:-php}
config=${PHP_CONFIG:-php-config}
"$php_bin" -n -r 'exit(PHP_OS_FAMILY === "Linux" && PHP_VERSION_ID >= 80600 ? 0 : 1);' || {
    echo 'Use a Linux PHP 8.6+ CLI and matching php-config.' >&2
    exit 1
}
[[ $("$php_bin" -n -r 'echo PHP_VERSION_ID;') == "$("$config" --vernum)" ]] || {
    echo 'The CLI and development headers must match.' >&2
    exit 1
}
mkdir -p var
out=$(mktemp -d "$PWD/var/listener.XXXXXXXX")
trap 'rm -f "$out/readiness.so" "$out/benchmark.so"; rmdir "$out"' EXIT
read -ra includes <<< "$("$config" --includes)"
build() {
    "${CC:-cc}" -O3 -Wall -shared -fPIC "${includes[@]}" "tests/listener/$1.c" -o "$out/$1.so"
}
build readiness
"$php_bin" -n -d extension="$out/readiness.so" -r 'check_readiness();'
if [[ ${1:-} == --benchmark ]]; then
    build benchmark
    "$php_bin" -n -d extension="$out/benchmark.so" -r 'bench_listener();'
fi
