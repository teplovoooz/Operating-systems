FROM debian:bookworm-slim

RUN apt-get update \
    && apt-get install -y --no-install-recommends util-linux \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /shared
COPY worker.sh /usr/local/bin/worker.sh

ENTRYPOINT ["/bin/sh", "/usr/local/bin/worker.sh"]
