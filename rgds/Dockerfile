FROM --platform=linux/arm64 debian:trixie
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build git curl ca-certificates pkg-config python3 patch xz-utils \
    glslc xxd libflac-dev libogg-dev \
    libdrm-dev libgbm-dev libegl-dev libgles-dev libasound2-dev zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*
