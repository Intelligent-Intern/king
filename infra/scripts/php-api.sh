#!/usr/bin/env bash
# Upstream php-config does not provide Debian's --phpapi switch.
# Read the API of the selected development headers, never the default CLI.
king_php_api() {
    local config="$1" include_dir api
    include_dir="$("$config" --include-dir)" || return 1
    api="$(awk '$1 == "#define" && $2 == "PHP_API_VERSION" {print $3}' \
        "$include_dir/main/php.h")" || return 1
    if [[ ! "$api" =~ ^[0-9]{8}$ ]]; then
        echo "Missing or ambiguous PHP_API_VERSION in $include_dir/main/php.h" >&2
        return 1
    fi
    printf '%s\n' "$api"
}
