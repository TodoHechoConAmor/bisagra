#!/bin/zsh
# Compila en build/win la versión de Windows, desde un Mac: el programa, el instalador y el traductor. No necesita ningún
# juego ni Windows. Hacen falta Rust (con el destino x86_64-pc-windows-gnu), cmake, ninja y python3; lo demás se descarga.
set -e
W=${0:A:h}; cd $W; mkdir -p dep build
baja() { [ -f dep/$1 ] || curl -fL -o dep/$1 $2; echo "$3  dep/$1" | shasum -a 256 -c - >/dev/null || { echo "dep/$1 no es el esperado"; exit 1; }; }
baja SDL.tgz https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
baja zig.whl https://files.pythonhosted.org/packages/ea/e1/4a9a97324fcf2d292c14a2e0121ea0df86c01d0c307ea24fa35aebaccd15/ziglang-0.17.1-py3-none-macosx_13_0_arm64.whl 09953b6af7f64168b915180a42774f520f92d86ef6331b28e33915c7e1f0bb23
[ -d port/SDL3-3.4.22 ] || tar xzf dep/SDL.tgz -C port
[ -d dep/zig ] || { mkdir dep/zig; unzip -q dep/zig.whl -d dep/zig; }
export RUSTFLAGS="--remap-path-prefix=$W=. --remap-path-prefix=${CARGO_HOME:-$HOME/.cargo}=cargo --remap-path-prefix=$HOME=~ -C strip=symbols -C target-cpu=x86-64-v2"
export CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=$W/port/win/zig/rust-cc
cargo build --locked --release --target x86_64-pc-windows-gnu --manifest-path nds-nx/core/Cargo.toml --target-dir build/core
cmake -G Ninja -S port -B build/win -DCMAKE_TOOLCHAIN_FILE=$W/port/win/zig.cmake -DCMAKE_BUILD_TYPE=Release >/dev/null
ninja -C build/win bisagra instalador
dep/zig/ziglang/zig clang --target=x86_64-pc-windows-gnu -march=x86-64-v2 -nostdinc -nostdinc++ -O1 -c port/win/apoyo.cpp -o build/win/apoyo.o
for x in bisagra instalador; do grep -qa 'activeCodePage' build/win/$x.exe || { echo "a $x.exe le falta el manifiesto"; exit 1; }; done
