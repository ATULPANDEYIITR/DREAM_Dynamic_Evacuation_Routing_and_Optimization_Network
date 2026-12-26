# Build the C++17 CLI in a Debian stable environment.
FROM debian:bookworm-slim AS builder

RUN apt-get update \
    && apt-get install -y --no-install-recommends cmake g++ make \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY CMakeLists.txt ./
COPY main.cpp ./
COPY src ./src
RUN cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build /build --parallel 2

FROM debian:bookworm-slim AS runtime

RUN groupadd --gid 10001 dream \
    && useradd --uid 10001 --gid 10001 --create-home --shell /usr/sbin/nologin dream \
    && mkdir -p /opt/dream/examples \
    && chown -R 10001:10001 /opt/dream

COPY --from=builder /build/dream /usr/local/bin/dream
COPY examples/demo.dream /opt/dream/examples/demo.dream
COPY examples/demo.geojson /opt/dream/examples/demo.geojson
WORKDIR /opt/dream

USER 10001:10001
ENTRYPOINT ["dream"]
CMD ["--help"]
