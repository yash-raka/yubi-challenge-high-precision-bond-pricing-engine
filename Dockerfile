FROM debian:bookworm-20250113-slim

RUN apt-get update && apt-get install -y --no-install-recommends \
    g++=4:12.2.0-3 \
    make=4.3-4.1 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY . .

RUN make build

CMD ["make", "run"]
