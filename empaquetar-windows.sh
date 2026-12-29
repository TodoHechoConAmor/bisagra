#!/bin/zsh
# Hace build/Windows/Bisagra (la carpeta de la app) con lo que ha dejado compilar-windows.sh. DEST: otra carpeta. VER: otra
# versión. ENLACE y CLAVE: como en empaquetar.sh.
set -e
W=${0:A:h}; cd $W; D=${DEST:-$W/build/Windows}; VER=${VER:-$(cat VERSION)}; T=$(mktemp -d)/Bisagra; X=$T/traductor
ENLACE=${ENLACE-$(cat enlace.txt 2>/dev/null || true)}; CLAVE=${CLAVE-$(cat clave-publica.txt 2>/dev/null || true)}
[ -f dep/zig-win.whl ] || curl -fL -o dep/zig-win.whl https://files.pythonhosted.org/packages/c8/6c/2013114fa780f0cf490cdc98bdd5bf7dce706a5dbd86e50ec4132cf7d4b1/ziglang-0.17.1-py3-none-win_amd64.whl
echo "69c3dfc3aff6a297ec4017aa904782c0e450eb988982d7f675d83edce27526fb  dep/zig-win.whl" | shasum -a 256 -c - >/dev/null || { echo "dep/zig-win.whl no es el esperado"; exit 1; }
[ -d dep/zig-win ] || { mkdir dep/zig-win; unzip -q dep/zig-win.whl -d dep/zig-win; }
Z=dep/zig-win/ziglang; mkdir -p $X/lib $T/licencias
cp build/win/bisagra.exe $T/Bisagra.exe
python3 -c 'import json,sys; json.dump(dict(version=sys.argv[1],enlace=sys.argv[2],clave=sys.argv[3]),open(sys.argv[4],"w"),indent=1)' "$VER" "$ENLACE" "$CLAVE" $T/datos.json
L=$T/licencias; cp LICENSE $L/GPL-3.0.txt; cp TERCEROS.md $L/; cp nds-nx/ndskit/LICENSE $L/ndskit.txt; cp port/melon/libslirp/COPYRIGHT $L/libslirp.txt; cp port/SDL3-3.4.22/LICENSE.txt $L/SDL.txt; cp -R dep/zig-win/*.dist-info/licenses $L/zig
# el traductor: nds-core, clang con sus cabeceras, y con qué enlazar la DLL
cp build/core/x86_64-pc-windows-gnu/release/nds-core.exe $Z/zig.exe build/win/apoyo.o build/win/gen/libbisagra.a nds-nx/ndskit/runtime/arm.h datos/places.txt datos/perfil.txt $X/
cp -R cxx $X/cxx; cp -R $Z/lib/include $X/lib/include
# la receta: si no cambia nada de esto, vale la traducción que cada uno ya tiene
{ cat nds-nx/core/Cargo.lock nds-nx/core/src/*.rs nds-nx/ndskit/runtime/arm.h datos/*.txt cxx/* port/win/apoyo.cpp port/win/exporta.py; echo zig-0.17.1 windows; sed -n '/void work()/,/^};/p' port/win/preparar.cpp; } | shasum -a 256 | cut -c1-16 > $X/receta.txt
find $T -name .DS_Store -delete; chmod -R u+rwX,go+rX $T
rm -rf "$D/Bisagra"; mkdir -p "$D"; mv $T "$D/Bisagra"; du -sh "$D/Bisagra"; cat "$D/Bisagra/traductor/receta.txt"
