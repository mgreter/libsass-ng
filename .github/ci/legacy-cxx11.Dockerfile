FROM ubuntu:14.04@sha256:64483f3496c1373bfd55348e88694d1c4d0c9b660dee6bfef5e12f43b9933b30

RUN printf 'deb http://archive.ubuntu.com/ubuntu trusty main universe\ndeb http://archive.ubuntu.com/ubuntu trusty-updates main universe\ndeb http://archive.ubuntu.com/ubuntu trusty-security main universe\n' > /etc/apt/sources.list \
    && apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends build-essential clang-3.3 git \
    && rm -rf /var/lib/apt/lists/*

COPY make-4.1.tar.gz /tmp/make.tar.gz
RUN echo '9fc7a9783d3d2ea002aa1348f851875a2636116c433677453cc1d1acc3fc4d55  /tmp/make.tar.gz' | sha256sum -c - \
    && tar -xzf /tmp/make.tar.gz -C /tmp \
    && cd /tmp/make-4.1 \
    && ./configure --prefix=/usr/local \
    && make -j32 \
    && make -j32 install \
    && cd / \
    && rm -rf /tmp/make-4.1 /tmp/make.tar.gz
