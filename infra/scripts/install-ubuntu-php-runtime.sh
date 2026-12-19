#!/usr/bin/env bash

set -euo pipefail

PHP_VERSION="${1:-}"
ONDREJ_PHP_KEY_FINGERPRINT="B8DC7E53946656EFBCE4C1DD71DAEAAB4AD4CAB6"
APT_RETRY_OPTIONS=(
    -o Acquire::Retries=5
    -o Acquire::http::Timeout=30
    -o Acquire::https::Timeout=30
    -o Acquire::ForceIPv4=true
)

if [[ -z "${PHP_VERSION}" ]]; then
    echo "Usage: install-ubuntu-php-runtime.sh <php-version>" >&2
    exit 1
fi

if [[ ! "${PHP_VERSION}" =~ ^[0-9]+(\.[0-9]+)?$ ]]; then
    echo "Invalid PHP version: ${PHP_VERSION}" >&2
    exit 1
fi

normalize_ubuntu_sources_to_scheme() {
    local scheme="$1"
    local source_file=""

    for source_file in /etc/apt/sources.list /etc/apt/sources.list.d/ubuntu.sources; do
        if [[ -f "${source_file}" ]]; then
            sed -i \
                -e "s|https\\?://archive.ubuntu.com/ubuntu|${scheme}://archive.ubuntu.com/ubuntu|g" \
                -e "s|https\\?://security.ubuntu.com/ubuntu|${scheme}://security.ubuntu.com/ubuntu|g" \
                "${source_file}"
        fi
    done
}

install_ondrej_php_keyring() {
    local key_tmp=""
    local keyring_tmp=""
    local fingerprint=""

    key_tmp="$(mktemp)"
    keyring_tmp="$(mktemp)"

    if ! curl --retry 5 --retry-delay 2 --retry-connrefused --retry-all-errors -fsSL \
        'https://keyserver.ubuntu.com/pks/lookup?op=get&search=0xB8DC7E53946656EFBCE4C1DD71DAEAAB4AD4CAB6' \
        -o "${key_tmp}"; then
        rm -f "${key_tmp}" "${keyring_tmp}"
        return 1
    fi

    fingerprint="$(
        gpg --show-keys --with-colons "${key_tmp}" \
            | awk -F: '$1 == "fpr" { print $10; exit }'
    )"

    if [[ "${fingerprint}" != "${ONDREJ_PHP_KEY_FINGERPRINT}" ]]; then
        echo "Unexpected Ondrej PHP PPA key fingerprint: ${fingerprint:-<empty>}" >&2
        rm -f "${key_tmp}" "${keyring_tmp}"
        return 1
    fi

    if ! gpg --batch --yes --dearmor -o "${keyring_tmp}" "${key_tmp}"; then
        rm -f "${key_tmp}" "${keyring_tmp}"
        return 1
    fi

    install -m 0644 "${keyring_tmp}" /usr/share/keyrings/ondrej-php.gpg
    rm -f "${key_tmp}" "${keyring_tmp}"
}

normalize_ubuntu_sources_to_scheme http

apt-get "${APT_RETRY_OPTIONS[@]}" -o Acquire::Retries=0 update
apt-get -o Acquire::Retries=0 install -y --no-install-recommends --only-upgrade apt libapt-pkg6.0t64
for package in apt libapt-pkg6.0t64; do
    installed_apt_version="$(dpkg-query -W -f='${Version}' "${package}")"
    if ! dpkg --compare-versions "${installed_apt_version}" ge '2.8.4ubuntu0.1'; then
        echo "${package} ${installed_apt_version} is below required security version 2.8.4ubuntu0.1." >&2
        exit 1
    fi
done

apt-get install -y --no-install-recommends \
    ca-certificates \
    curl \
    gnupg \
    libcurl3t64-gnutls \
    libuuid1

normalize_ubuntu_sources_to_scheme https

apt-get "${APT_RETRY_OPTIONS[@]}" update

mkdir -p /usr/share/keyrings
install_ondrej_php_keyring

. /etc/os-release
if [[ -z "${VERSION_CODENAME:-}" || ! "${VERSION_CODENAME}" =~ ^[A-Za-z0-9._-]+$ ]]; then
    echo "Ubuntu VERSION_CODENAME is missing or invalid." >&2
    exit 1
fi

printf 'deb [signed-by=/usr/share/keyrings/ondrej-php.gpg] https://ppa.launchpadcontent.net/ondrej/php/ubuntu %s main\n' "${VERSION_CODENAME}" \
    > /etc/apt/sources.list.d/ondrej-php.list

apt-get "${APT_RETRY_OPTIONS[@]}" update

# Installing PHP alone leaves vulnerable packages from the pinned Ubuntu base
# untouched. Refresh all installed packages before producing runtime images.
apt-get "${APT_RETRY_OPTIONS[@]}" upgrade -y --no-install-recommends
apt-get install -y --no-install-recommends \
    libhttp-parser2.9 libnghttp2-14 \
    "php${PHP_VERSION}-cli" \
    "php${PHP_VERSION}-curl" \
    "php${PHP_VERSION}-mbstring" \
    "php${PHP_VERSION}-sockets" \
    "php${PHP_VERSION}-sqlite3" \
    "php${PHP_VERSION}-xml"

# Check the final installed packages, including dependencies first pulled in by PHP.
security_floors=(
    'dpkg 1.22.6ubuntu6.7'
    'perl-base 5.38.2-3.2ubuntu0.9'
    'curl 8.5.0-2ubuntu10.17'
    'libcurl4t64 8.5.0-2ubuntu10.17'
    'libcurl3t64-gnutls 8.5.0-2ubuntu10.17'
    'libc6 2.39-0ubuntu8.13'
    'libc-bin 2.39-0ubuntu8.13'
    'gcc-14-base 14.2.0-4ubuntu2~24.04.2'
    'libgcc-s1 14.2.0-4ubuntu2~24.04.2'
    'libstdc++6 14.2.0-4ubuntu2~24.04.2'
    'libzstd1 1.5.5+dfsg2-2ubuntu0.1'
    'libpcre2-8-0 10.42-4ubuntu2.2'
    'libgssapi-krb5-2 1.20.1-6ubuntu2.12'
    'libk5crypto3 1.20.1-6ubuntu2.12'
    'libkrb5-3 1.20.1-6ubuntu2.12'
    'libkrb5support0 1.20.1-6ubuntu2.12'
    'libsasl2-2 2.1.28+dfsg1-5ubuntu3.2'
    'libsasl2-modules-db 2.1.28+dfsg1-5ubuntu3.2'
    'libicu74 74.2-1ubuntu3.2'
)
for package_minimum in "${security_floors[@]}"; do
    read -r package minimum <<< "${package_minimum}"
    installed="$(dpkg-query -W -f='${Version}' "${package}")"
    if ! dpkg --compare-versions "${installed}" ge "${minimum}"; then
        echo "${package} ${installed} is below required security version ${minimum}." >&2
        exit 1
    fi
done

# PHP's 2026-10-21 security release fixes CVE-2026-109618/109619.
# https://www.php.net/releases/8_4_27.php
# Reject an outdated mirror instead of publishing a vulnerable supported runtime.
minimum_version=""
case "${PHP_VERSION}" in
    8.2) minimum_version=8.2.35 ;;
    8.3) minimum_version=8.3.36 ;;
    8.4) minimum_version=8.4.27 ;;
    8.5) minimum_version=8.5.12 ;;
esac
installed_version="$("/usr/bin/php${PHP_VERSION}" -n -r 'echo PHP_VERSION;')"
if [[ -n "${minimum_version}" ]] && ! dpkg --compare-versions "${installed_version}" ge "${minimum_version}"; then
    echo "PHP ${installed_version} is below required security version ${minimum_version}." >&2
    exit 1
fi

ln -sf "/usr/bin/php${PHP_VERSION}" /usr/local/bin/php
rm -rf /var/lib/apt/lists/*
