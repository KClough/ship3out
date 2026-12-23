FROM --platform=linux/arm64 debian:trixie
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential meson ninja-build git curl ca-certificates pkg-config python3 python3-mako python3-yaml python3-packaging \
    bison flex glslang-tools libdrm-dev libexpat1-dev zlib1g-dev libelf-dev xz-utils \
    llvm-19-dev libclang-19-dev clang-19 libclc-19 libclc-19-dev llvm-spirv-19 libllvmspirvlib-19-dev spirv-tools libpolly-19-dev \
    libvulkan1 vulkan-tools rustc bindgen cbindgen \
    && rm -rf /var/lib/apt/lists/*
