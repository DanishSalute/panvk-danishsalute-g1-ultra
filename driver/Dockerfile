# Build environment for our PanVK fork: Ubuntu, Android NDK r29, Rust with the Android target.
# Files the build does not need are deleted in the step that brings them. Deleting them in a later step would not free any space.
FROM ubuntu:26.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential git curl ca-certificates unzip python3 python3-mako python3-yaml python3-packaging python3-setuptools \
    meson ninja-build ccache pkg-config bison flex glslang-tools gettext \
    llvm-21-dev llvm-dev libclang-21-dev libclang-dev clang libclc-21-dev libclc-21 spirv-tools libllvmspirvlib-21-dev \
    bindgen libdrm-dev libexpat1-dev zlib1g-dev libzstd-dev libelf-dev libudev-dev cbindgen zip xz-utils \
    libx11-dev libxcb1-dev libxcb-dri3-dev libxcb-present-dev libxcb-sync-dev libxcb-shm0-dev libxcb-randr0-dev \
    libxcb-xfixes0-dev libxshmfence-dev libx11-xcb-dev libxcb-keysyms1-dev x11proto-dev libclang-cpp21-dev spirv-tools-dev cmake \
 && rm -rf /var/lib/apt/lists/* && rm -f /usr/lib/llvm-21/lib/libLLVM*.a /usr/lib/llvm-21/lib/libclang*.a /usr/lib/llvm-21/bin/llvm-exegesis
RUN curl -fsSL --retry 8 --retry-delay 5 --retry-all-errors --retry-connrefused https://sh.rustup.rs -o /tmp/rustup.sh && sh /tmp/rustup.sh -y --default-toolchain 1.100.1 --profile minimal --component rustfmt --target aarch64-linux-android && rm /tmp/rustup.sh
ENV PATH=/root/.cargo/bin:$PATH
# Ubuntu ships bindgen 0.72.1, which is outside the versions Mesa rejects.
RUN curl -fsSL --retry 8 --retry-delay 5 --retry-all-errors --retry-connrefused https://dl.google.com/android/repository/android-ndk-r29-linux.zip -o /tmp/ndk.zip && mkdir -p /opt/android-sdk/ndk \
 && unzip -q /tmp/ndk.zip -d /opt/android-sdk/ndk && rm /tmp/ndk.zip \
 && cd /opt/android-sdk/ndk/*/ && rm -rf simpleperf shader-tools && cd toolchains/llvm/prebuilt/linux-x86_64 \
 && rm -rf musl python3 lib/liblldb* lib/x86_64-w64-windows-gnu sysroot/usr/lib/riscv64-linux-android sysroot/usr/lib/x86_64-linux-android \
    sysroot/usr/lib/i686-linux-android sysroot/usr/lib/arm-linux-androideabi \
 && (cd bin && rm -f lldb* clangd clang-check clang-tidy clang-format clang-scan-deps llvm-bolt dsymutil llvm-dwp llvm-cfi-verify llvm-ml sancov) \
 && find lib/clang/*/lib/linux -mindepth 1 -maxdepth 1 ! -name '*aarch64*' -exec rm -rf {} +
ENV ANDROID_HOME=/opt/android-sdk CCACHE_DIR=/work/ccache
WORKDIR /work
