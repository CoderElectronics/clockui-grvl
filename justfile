# everything the build makes is in build/: build/host, build/armv6 and build/arm64, and the packages
build_dir := "build"

build:
    cmake -S . -B {{build_dir}}/host -G Ninja
    cmake --build {{build_dir}}/host

run:
	CLOCKUI_CURSOR=1 ./{{build_dir}}/host/clockui

clean:
    rm -rf {{build_dir}}

# container cross compilation system
container_run := "container run --rm -m 6G -c 8 -v " + justfile_directory() + ":/work -w /work clockui-build"

container-start:
    container system start --enable-kernel-install || true

image:
    container build -t clockui-build -f scripts/containers/Containerfile scripts/containers

build-armv6:
    {{container_run}} sh -c "cmake -S . -B {{build_dir}}/armv6 -G Ninja -DCMAKE_TOOLCHAIN_FILE=scripts/armv6-rpi.cmake -DWITH_NEON=OFF -DWITH_ACLE=OFF && cmake --build {{build_dir}}/armv6"

build-arm64:
    {{container_run}} sh -c "cmake -S . -B {{build_dir}}/arm64 -G Ninja && cmake --build {{build_dir}}/arm64"

# package <armv6|arm64> makes build/clockui-grvl-<target>.zip (extracts to clockui-grvl-<target>/ with the executable, romfs and platform.json)
package target:
    rm -rf {{build_dir}}/clockui-grvl-{{target}} && mkdir -p {{build_dir}}/clockui-grvl-{{target}}
    cp {{build_dir}}/{{target}}/clockui {{build_dir}}/clockui-grvl-{{target}}/clockui
    cp -r romfs {{build_dir}}/clockui-grvl-{{target}}/romfs
    cp platform.example.json {{build_dir}}/clockui-grvl-{{target}}/platform.json
    cp clockui-grvl.example.service {{build_dir}}/clockui-grvl-{{target}}/clockui-grvl.service
    cd {{build_dir}} && rm -f clockui-grvl-{{target}}.zip && zip -qr clockui-grvl-{{target}}.zip clockui-grvl-{{target}} && rm -r clockui-grvl-{{target}}
