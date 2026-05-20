FROM ghcr.io/userver-framework/ubuntu-22.04-userver-pg:v2.13 AS build

WORKDIR /app
COPY . .
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -GNinja \
    && cmake --build build -j"$(nproc)"

FROM ghcr.io/userver-framework/ubuntu-22.04-userver-pg:v2.13

WORKDIR /app
COPY --from=build /app/build/booking_service /app/booking_service
COPY config /app/config
COPY openapi.yaml /app/openapi.yaml

EXPOSE 8080
CMD ["/app/booking_service", "-c", "/app/config/static_config.yaml"]
