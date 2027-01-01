#!/bin/zsh
# Compila en build/ipad la versión para iPad; con SIM=1, en build/ipad-sim la del simulador. No necesita ningún juego. Hace
# falta Xcode (no basta con sus herramientas de línea de órdenes), cmake y ninja; SDL se descarga. Después, empaquetar-ipad.sh.
set -e
W=${0:A:h}; cd $W; mkdir -p dep build
[ -f dep/SDL.tgz ] || curl -fL -o dep/SDL.tgz https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
echo "60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427  dep/SDL.tgz" | shasum -a 256 -c - >/dev/null || { echo "dep/SDL.tgz no es el esperado"; exit 1; }
[ -d port/SDL3-3.4.22 ] || tar xzf dep/SDL.tgz -C port
[ -n "$SIM" ] && { B=build/ipad-sim; S=iphonesimulator; } || { B=build/ipad; S=iphoneos; }
cmake -G Ninja -S port -B $B -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=$S -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0 -DCMAKE_BUILD_TYPE=Release >/dev/null
ninja -C $B bisagra
