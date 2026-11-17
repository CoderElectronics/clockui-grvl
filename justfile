build_dir := "build"

build:
    cmake -S . -B {{build_dir}} -G Ninja
    cmake --build {{build_dir}}

clean:
    rm -rf {{build_dir}}
