FROM ubuntu:14.04@sha256:64483f3496c1373bfd55348e88694d1c4d0c9b660dee6bfef5e12f43b9933b30

RUN printf 'deb http://archive.ubuntu.com/ubuntu trusty main universe\ndeb http://archive.ubuntu.com/ubuntu trusty-updates main universe\ndeb http://archive.ubuntu.com/ubuntu trusty-security main universe\n' > /etc/apt/sources.list \
    && apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends build-essential clang-3.3 git \
    && rm -rf /var/lib/apt/lists/*

COPY make-dfsg_4.1.orig.tar.gz /tmp/make.tar.gz
RUN echo 'b3ed04fb6718289e4a430afbe2df6ecba9177aad9f6d09aaf38e5409262ca8a3  /tmp/make.tar.gz' | sha256sum -c - \
    && tar -xzf /tmp/make.tar.gz -C /tmp \
    && cd /tmp/make-dfsg-4.1 \
    && ./configure --prefix=/usr/local \
    && make -j32 \
    && make -j32 install \
    && cd / \
    && rm -rf /tmp/make-dfsg-4.1 /tmp/make.tar.gz
