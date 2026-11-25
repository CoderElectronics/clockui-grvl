build_dir := "build"

build:
    cmake -S . -B {{build_dir}} -G Ninja
    cmake --build {{build_dir}}

run:
	./build/clockui

clean:
    rm -rf {{build_dir}} build-armv6 build-arm64 dist package package.zip || true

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
