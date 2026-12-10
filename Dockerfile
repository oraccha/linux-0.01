FROM --platform=linux/amd64 debian:bookworm
RUN apt-get update && apt-get install -y --no-install-recommends \
    gcc gcc-multilib binutils make bin86 util-linux file xxd ncompress python3 \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /work
