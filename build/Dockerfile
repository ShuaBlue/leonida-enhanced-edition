# Build image for Leonida Enhanced Edition: the toolchain VI-Patch's release ELFs were built with.
#
# VI-Patch 1.9.2's ELFs carry `.comment` "Ubuntu clang version 18.1.8 (20ubuntu8)" and "Linker: Ubuntu LLD 18.1.8":
# clang-18 from Ubuntu 26.04, with the PS5 Payload SDK v0.42 release zip. The radio parts also need nasm and xxd
# (radiocustom), gcc and binutils (the in-game caves), cmake and ninja (the radio player), and rev from bsdextrautils
# (the SDK's prospero-ar).
#
#   docker build -t leonida-ee-build build        (build/build.sh does this)
FROM ubuntu:26.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
      ca-certificates curl unzip make python3 git file \
      clang-18 lld-18 llvm-18 llvm-18-dev \
      gcc libc6-dev binutils nasm xxd cmake ninja-build bsdextrautils \
 && rm -rf /var/lib/apt/lists/*

ARG SDK_TAG=v0.42
ARG SDK_SHA256=8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da
RUN curl -fsSL -o /tmp/sdk.zip "https://github.com/ps5-payload-dev/sdk/releases/download/${SDK_TAG}/ps5-payload-sdk.zip" \
 && echo "${SDK_SHA256}  /tmp/sdk.zip" | sha256sum -c - \
 && unzip -q /tmp/sdk.zip -d /opt \
 && rm /tmp/sdk.zip \
 && test -x /opt/ps5-payload-sdk/bin/prospero-clang

ENV PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk LLVM_CONFIG=/usr/bin/llvm-config-18
WORKDIR /src
