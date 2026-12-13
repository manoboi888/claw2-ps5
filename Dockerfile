FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && \
    apt-get install -y --no-install-recommends \
      ca-certificates \
      clang-18 \
      lld-18 \
      llvm-18 \
      libclang-rt-18-dev \
      cmake \
      ninja-build \
      pkg-config \
      python3 \
      python3-pil \
      git \
      curl \
      wget \
      zip \
      unzip \
      patch \
      file \
      wabt \
      libsdl2-dev \
      xz-utils \
      meson \
      python3-mako \
      python3-yaml \
      python3-packaging \
      bison \
      flex \
      llvm-18-dev \
      libclang-18-dev \
      libclc-18-dev \
      libllvmspirvlib-18-dev \
      spirv-tools \
      glslang-tools \
      zlib1g-dev && \
    rm -rf /var/lib/apt/lists/*

RUN apt-get update && \
    apt-get install -y --no-install-recommends python3-pip && \
    pip3 install --break-system-packages meson==1.10.1 && \
    rm -rf /var/lib/apt/lists/*

# Ensure clang-18 / lld-18 are also reachable as clang / ld.lld if needed
RUN ln -sf /usr/bin/clang-18 /usr/local/bin/clang && \
    ln -sf /usr/bin/clang++-18 /usr/local/bin/clang++ && \
    ln -sf /usr/bin/lld-18 /usr/local/bin/lld && \
    ln -sf /usr/bin/llvm-ar-18 /usr/local/bin/llvm-ar && \
    ln -sf /usr/bin/llvm-ranlib-18 /usr/local/bin/llvm-ranlib

WORKDIR /work
