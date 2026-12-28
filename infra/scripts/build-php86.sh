#!/usr/bin/env bash
# Build the same NTS CLI natively for the extension tests and the release image.
set -euo pipefail
version=8.6.1
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
cd "$build"
sudo apt-get -o Acquire::Retries=4 update
sudo apt-get install -y --no-install-recommends build-essential pkg-config libxml2-dev libssl-dev libcurl4-openssl-dev libonig-dev zlib1g-dev libsodium-dev autoconf bison re2c
curl -fsSL --retry 4 "https://www.php.net/distributions/php-$version.tar.xz" -o php.tar.xz
echo '0f10e14e6ba8727db99623ec63f71db63f7057bb64553b6da5b6332673cb95dd  php.tar.xz' | sha256sum -c -
tar -xf php.tar.xz --strip-components=1
prefix="$RUNNER_TEMP/king-php86"
./configure --prefix="$prefix" --with-config-file-path=/etc/php/8.6/cli \
  --with-config-file-scan-dir=/etc/php/8.6/cli/conf.d --disable-zts --disable-cgi \
  --disable-phpdbg --enable-pcntl --enable-sockets --enable-mbstring --with-curl \
  --with-openssl --with-zlib --without-sqlite3 --without-pdo-sqlite --with-sodium
make -j"$(nproc)" > build.log || { tail -100 build.log; exit 1; }
make install
"$prefix/bin/php" -n -r 'exit(PHP_ZTS || PHP_VERSION !== "8.6.1" ? 1 : 0);'
echo "$prefix/bin" >> "$GITHUB_PATH"
mkdir -p "$RUNNER_TEMP/cli86"
cp "$prefix/bin/php" php.ini-production LICENSE "$RUNNER_TEMP/cli86/"
strip "$RUNNER_TEMP/cli86/php"
