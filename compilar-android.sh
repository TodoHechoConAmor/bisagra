#!/bin/zsh
# Compila en build/android la versión de Android, desde un Mac: libmain.so y el traductor. No necesita ningún juego. Hacen
# falta el SDK de Android (ANDROID_SDK) con su NDK, Rust (con el destino aarch64-linux-android), cmake y ninja; lo demás se
# descarga.
set -e
W=${0:A:h}; cd $W; mkdir -p dep build
SDK=${ANDROID_SDK:-$HOME/Library/Android/sdk}; NDK=${ANDROID_NDK:-$(ls -d $SDK/ndk/* | sort -V | tail -1)}; N=$(echo $NDK/toolchains/llvm/prebuilt/*/bin)
baja() { [ -f dep/$1 ] || curl -fL -o dep/$1 $2; echo "$3  dep/$1" | shasum -a 256 -c - >/dev/null || { echo "dep/$1 no es el esperado"; exit 1; }; }
baja SDL.tgz https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
baja zig-linux-arm.whl https://files.pythonhosted.org/packages/91/72/bb7c4f098ba3e535fa2ebefd9f26327ba63fb0672562959255cb5dd37aff/ziglang-0.17.1-py3-none-manylinux_2_17_aarch64.manylinux2014_aarch64.musllinux_1_1_aarch64.whl b7c5f02fccd40f89b999ee16a1f5ddced56e6182370f8affe494bcf8a28cf07e
[ -d port/SDL3-3.4.22 ] || tar xzf dep/SDL.tgz -C port
[ -d dep/zig-android ] || { mkdir dep/zig-android; unzip -q dep/zig-linux-arm.whl -d dep/zig-android; }
export RUSTFLAGS="--remap-path-prefix=$W=. --remap-path-prefix=${CARGO_HOME:-$HOME/.cargo}=cargo --remap-path-prefix=$HOME=~ -C strip=symbols -C link-arg=-Wl,-z,max-page-size=16384"
export CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER=$N/aarch64-linux-android29-clang
cargo build --locked --release --target aarch64-linux-android --manifest-path nds-nx/core/Cargo.toml --target-dir build/core
cmake -G Ninja -S port -B build/android -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 \
  -DANDROID_STL=c++_shared -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DCMAKE_BUILD_TYPE=Release >/dev/null
ninja -C build/android bisagra
# lo que se enlaza con la traducción en cada móvil
$N/aarch64-linux-android29-clang -c port/android/apoyo.cpp -o build/android/apoyo.o
$N/aarch64-linux-android29-clang -shared -nostdlib -fno-builtin -w -Wl,-soname,libc.so -s port/android/libc.cpp -o build/android/libc.so
echo $NDK > build/android/ndk.txt
