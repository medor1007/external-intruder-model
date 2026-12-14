FROM ubuntu:24.04 AS build
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    g++ cmake make pkg-config libssl-dev qt6-base-dev qt6-qpa-plugins fonts-dejavu-core \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /work
COPY CMakeLists.txt ./
COPY src/ src/
COPY tests/ tests/
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j 2 && chown -R ubuntu:ubuntu build
USER ubuntu
RUN ctest --test-dir /work/build --output-on-failure
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    libqt6widgets6t64 qt6-qpa-plugins qt6-wayland qt6-translations-l10n libssl3t64 fonts-dejavu-core \
    && rm -rf /var/lib/apt/lists/* && mkdir /data /run/mvn && chown ubuntu:ubuntu /data /run/mvn && chmod 700 /run/mvn
COPY --from=build /work/build/mvn /usr/local/bin/mvn
ENV LANG=C.UTF-8 XDG_DATA_HOME=/data XDG_RUNTIME_DIR=/run/mvn QT_QPA_PLATFORM=wayland WAYLAND_DISPLAY=wayland-0
USER ubuntu
ENTRYPOINT ["/usr/local/bin/mvn"]
