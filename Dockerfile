FROM python:3.12-slim-bookworm@sha256:44cf1793efa7c7a476bb0f2cff81443f4a072c90c1cb127e2924933daa3e8c64 AS base
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl g++ git unzip xz-utils zstd \
    && rm -rf /var/lib/apt/lists/*
COPY tools/requirements-build.txt /tmp/requirements-build.txt
ARG PIP_INDEX_URL=https://pypi.org/simple
# Lock the two Linux CPython wheels while taking the version from the native build.
RUN sed 's/$/ --hash=sha256:d9c7f76c0673154f044e9d78c8655fb4213f6ca31a836df48b40fe5d187717b9 --hash=sha256:78cb2c6865a35ab8ff8b75fd122f6033b92a62c82801110e48ddd6c936a45d91/' /tmp/requirements-build.txt > /tmp/linux-wheels.txt \
    && pip install --only-binary=:all: --require-hashes --no-cache-dir -r /tmp/linux-wheels.txt
WORKDIR /src
ENV PYTHONDONTWRITEBYTECODE=1

FROM base AS verify
ARG TARGETARCH
COPY rules/lean-toolchain /tmp/lean-toolchain
RUN set -eu; version=$(sed 's|^leanprover/lean4:v||' /tmp/lean-toolchain); \
    case "$TARGETARCH" in arm64) arch=linux_aarch64; sha=237f8ef43fb40d16681871fb04b2c56f023afc02a5a3877831d35dd493823c23;; amd64) arch=linux; sha=b14f5e5159219dd1a1956c3b806813319f5e94ccd5bdfd56f54520609a5bb5ec;; *) exit 1;; esac; \
    curl -fLsS --retry 3 "https://github.com/leanprover/lean4/releases/download/v${version}/lean-${version}-${arch}.tar.zst" -o /tmp/lean.tar.zst; \
    echo "$sha  /tmp/lean.tar.zst" | sha256sum -c -; mkdir /opt/lean; tar --zstd -xf /tmp/lean.tar.zst -C /opt/lean --strip-components=1; rm /tmp/lean.tar.zst
ENV PATH="/opt/lean/bin:${PATH}"
CMD ["sh", "docker/verify.sh"]

FROM base AS firmware
ARG TARGETARCH
ENV ARDUINO_BOARD_MANAGER_ADDITIONAL_URLS=https://espressif.github.io/arduino-esp32/package_esp32_index.json
RUN set -eu; case "$TARGETARCH" in arm64) arch=ARM64; sha=2ed4e1436bb3be1265966af8eba95dd25e28f3a9f92d0a58d371ed14dbaf550f;; amd64) arch=64bit; sha=321ee249f44c78053234fec0f36101092bc6021bf24939e15e0cc2449c5ed250;; *) exit 1;; esac; \
    file="arduino-cli_1.6.0_Linux_${arch}.tar.gz"; cd /tmp; \
    curl -fLsS --retry 3 "https://downloads.arduino.cc/arduino-cli/$file" -o "$file"; \
    echo "$sha  $file" | sha256sum -c -; \
    tar -xzf "$file" -C /usr/local/bin arduino-cli; rm "$file"
RUN arduino-cli core update-index && arduino-cli core install esp32:esp32@4.0.0 && arduino-cli cache clean
CMD ["sh", "docker/build.sh"]
