build_dir := "build"

build:
    cmake -S . -B {{build_dir}} -G Ninja
    cmake --build {{build_dir}}

run:
	./build/clockui

clean:
    rm -rf {{build_dir}} build-armv6 build-arm64
    rm -rf package || true
    rm package.zip || true

create_package:
    mkdir package
    cp build/clockui package/clockui
    cp -r romfs package/romfs
    cp platform.example.json package/platform.json
    zip -r package.zip package
    rm -r package

# Cross builds for the Raspberry Pi Zero family, in a Linux container (Apple `container`, macOS 26+).
# armv6: Pi Zero / Zero W, also runs on every other 32-bit Raspberry Pi OS. arm64: Pi Zero 2 W with 64-bit Raspberry Pi OS.
container_run := "container run --rm -m 6G -c 8 -v " + justfile_directory() + ":/work -w /work clockui-build"

container-start:
    container system start --enable-kernel-install || true

image:
    container build -t clockui-build -f containers/Containerfile containers

build-armv6:
    {{container_run}} sh -c "cmake -S . -B build-armv6 -G Ninja -DCMAKE_TOOLCHAIN_FILE=toolchains/armv6-rpi.cmake -DWITH_NEON=OFF -DWITH_ACLE=OFF && cmake --build build-armv6"

build-arm64:
    {{container_run}} sh -c "cmake -S . -B build-arm64 -G Ninja && cmake --build build-arm64"

# package <armv6|arm64> makes dist/clockui-<target>.zip with the executable, romfs and platform.json
package target:
    rm -rf dist/{{target}} && mkdir -p dist/{{target}}
    cp build-{{target}}/clockui dist/{{target}}/clockui
    cp -r romfs dist/{{target}}/romfs
    cp platform.example.json dist/{{target}}/platform.json
    cd dist && rm -f clockui-{{target}}.zip && zip -qr clockui-{{target}}.zip {{target}} && rm -r {{target}}
