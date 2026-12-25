FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates curl flac gcc genisoimage git libc6-dev make mame-tools \
    meson ninja-build pkg-config python3 unzip \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /work
