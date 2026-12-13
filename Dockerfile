FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

COPY deps/apt-packages.txt /tmp/apt-packages.txt

RUN apt-get update && \
    apt-get install -y --no-install-recommends \
      $(grep -Ev '^[[:space:]]*(#|$)' /tmp/apt-packages.txt) && \
    rm -rf /var/lib/apt/lists/* /var/cache/apt/archives/*.deb /var/cache/apt/archives/partial/* /var/cache/apt/*.bin /tmp/apt-packages.txt

# Ensure clang-18 / lld-18 are also reachable as clang / ld.lld if needed
RUN ln -sf /usr/bin/clang-18 /usr/local/bin/clang && \
    ln -sf /usr/bin/clang++-18 /usr/local/bin/clang++ && \
    ln -sf /usr/bin/lld-18 /usr/local/bin/lld && \
    ln -sf /usr/bin/ld.lld-18 /usr/local/bin/ld.lld && \
    ln -sf /usr/bin/llvm-ar-18 /usr/local/bin/llvm-ar && \
    ln -sf /usr/bin/llvm-ranlib-18 /usr/local/bin/llvm-ranlib

WORKDIR /work
