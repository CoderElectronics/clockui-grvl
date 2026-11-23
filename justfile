build_dir := "build"

build:
    cmake -S . -B {{build_dir}} -G Ninja
    cmake --build {{build_dir}}

run:
	./build/clockui

clean:
    rm -rf {{build_dir}}
    rm -rf package || true
    rm package.zip || true

create_package:
    mkdir package
    cp build/clockui package/clockui
    cp -r romfs package/romfs
    cp platform.example.json package/platform.json
    zip -r package.zip package
    rm -r package
