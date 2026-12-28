# syntax=docker/dockerfile:1.7@sha256:a57df69d0ea827fb7266491f2813635de6f17269be881f696fbfdf2d83dda33e

ARG PHP_VERSION=8.5
ARG PHP_BASE_IMAGE=ubuntu:24.04@sha256:fe81560990fae86dc4743202b2cb4d3df98d0bcf949173cecef15ce1127ef852

FROM debian:bookworm-slim@sha256:99c0b25c46d0214d5a2091092e7908907dcaecd6a962cde0ac700acee222b6f3 AS package

ARG PHP_VERSION
ARG TARGETARCH

RUN --mount=type=bind,source=dist/docker-packages,target=/mnt/packages,readonly \
    set -eux; \
    package_dir="/mnt/packages/php${PHP_VERSION}/linux-${TARGETARCH}"; \
    test -d "${package_dir}"; \
    mkdir -p /tmp/king-package-input /opt/king/package; \
    cp -a "${package_dir}/." /tmp/king-package-input/; \
    cd /tmp/king-package-input; \
    sha256sum -c ./*.sha256; \
    archive="$(find . -maxdepth 1 -type f -name '*.tar.gz' | head -n 1)"; \
    test -n "${archive}"; \
    tar -xzf "${archive}" -C /opt/king/package --strip-components=1

FROM ${PHP_BASE_IMAGE} AS assemble

ARG TARGETARCH
ARG PHP_VERSION
ARG PHP_BASE_IMAGE
ARG BUILD_DATE
ARG VCS_REF
ENV DEBIAN_FRONTEND=noninteractive

RUN --mount=type=bind,source=dist/docker-packages,target=/mnt/packages,readonly \
    --mount=type=bind,source=infra/scripts/install-ubuntu-php-runtime.sh,target=/tmp/install-ubuntu-php-runtime.sh,readonly \
    set -eux; \
    if [ "$PHP_VERSION" = 8.6 ]; then \
      apt-get -o Acquire::Retries=5 update; \
      apt-get upgrade -y --no-install-recommends; \
      apt-get install -y --no-install-recommends ca-certificates libcurl4t64 libonig5 libxml2 libssl3t64 libhttp-parser2.9 libnghttp2-14 libstdc++6 zlib1g libsodium23 tzdata; \
      cli="/mnt/packages/cli86-linux-$TARGETARCH"; \
      install -m755 "$cli/php" /usr/bin/php8.6; \
      ln -s /usr/bin/php8.6 /usr/local/bin/php; \
      mkdir -p /etc/php/8.6/cli/conf.d /king-root/usr/share/doc/php8.6; \
      cp "$cli/php.ini-production" /etc/php/8.6/cli/php.ini; \
      cp "$cli/LICENSE" /king-root/usr/share/doc/php8.6/copyright; \
      php -r 'exit(PHP_ZTS || PHP_VERSION !== "8.6.1" ? 1 : 0);'; \
    else \
      /tmp/install-ubuntu-php-runtime.sh "$PHP_VERSION"; \
    fi

RUN mkdir -p /opt/king /workspace

COPY --from=package /opt/king/package /opt/king/package
COPY docs/iibin.md /opt/king/package/docs/IIBIN-MIGRATION.md

ENV KING_LSQUIC_LIBRARY=/opt/king/package/runtime/liblsquic.so \
    LD_LIBRARY_PATH=/opt/king/package/runtime

ARG KING_WITH_SQLITE=0
RUN --mount=type=bind,source=infra/scripts/assemble-php-runtime.sh,target=/tmp/assemble,readonly \
    /tmp/assemble "$PHP_VERSION" "$KING_WITH_SQLITE"

FROM scratch
ARG BUILD_DATE
ARG VCS_REF
LABEL org.opencontainers.image.title="king" \
      org.opencontainers.image.description="King PHP extension runtime image" \
      org.opencontainers.image.created="${BUILD_DATE}" \
      org.opencontainers.image.revision="${VCS_REF}"

COPY --from=assemble /king-root/ /
ENV KING_LSQUIC_LIBRARY=/opt/king/package/runtime/liblsquic.so \
    LD_LIBRARY_PATH=/opt/king/package/runtime
WORKDIR /workspace
RUN php -d king.security_allow_config_override=1 /opt/king/package/bin/smoke.php
CMD ["php", "-v"]
