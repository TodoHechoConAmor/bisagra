#!/bin/zsh
# Hace build/Bisagra.app con lo que ha dejado compilar.sh. DEST: otra ruta. VER: otra versión.
# ENLACE: de dónde se actualiza (…/releases/latest/download/). CLAVE: la clave pública de las actualizaciones.
set -e
W=${0:A:h}; cd $W; A=${DEST:-$W/build/Bisagra.app}; VER=${VER:-$(cat VERSION)}; T=$(mktemp -d)/Bisagra.app
ENLACE=${ENLACE-$(cat enlace.txt 2>/dev/null || true)}; CLAVE=${CLAVE-$(cat clave-publica.txt 2>/dev/null || true)}
R=$T/Contents/Resources; X=$R/traductor; Z=dep/zig/ziglang
mkdir -p $T/Contents/MacOS $X/lib/libc
cp build/port/bisagra $T/Contents/MacOS/bisagra; strip -x $T/Contents/MacOS/bisagra
cp icono.icns $R/icono.icns; mkdir $R/licencias; cp LICENSE $R/licencias/GPL-3.0.txt; cp TERCEROS.md nds-nx/ndskit/LICENSE $R/licencias/; mv $R/licencias/LICENSE $R/licencias/ndskit.txt
cp port/melon/libslirp/COPYRIGHT $R/licencias/libslirp.txt; cp port/SDL3-3.4.22/LICENSE.txt $R/licencias/SDL.txt; cp -R dep/zig/*.dist-info/licenses $R/licencias/zig
# el traductor: nds-core, clang con sus cabeceras, y lo justo de Zig para enlazar
cp build/core/release/nds-core $X/; cp $Z/zig $X/zig; strip -x $X/zig 2>/dev/null; chmod 755 $X/zig $X/nds-core
cp nds-nx/ndskit/runtime/arm.h datos/places.txt datos/perfil.txt $X/; cp -R cxx $X/cxx
for d in include std compiler compiler_rt libc/darwin; do cp -R $Z/lib/$d $X/lib/$d; done; cp $Z/lib/*.zig $X/lib/
codesign -s - --force $X/zig; codesign -s - --force $X/nds-core
# la receta: si no cambia nada de esto, vale la traducción que cada uno ya tiene. (nds-core, por sus fuentes)
{ cat nds-nx/core/Cargo.lock nds-nx/core/src/*.rs nds-nx/ndskit/runtime/arm.h datos/*.txt cxx/*; echo zig-0.17.1; sed -n '/void work()/,/^};/p' port/preparar.mm; } | shasum -a 256 | cut -c1-16 > $X/receta.txt
cat > $T/Contents/Info.plist <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>bisagra</string>
<key>CFBundleIdentifier</key><string>app.bisagra</string>
<key>CFBundleName</key><string>Bisagra</string>
<key>CFBundleIconFile</key><string>icono</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$VER</string>
<key>BBActualizaciones</key><string>$ENLACE</string>
<key>BBClave</key><string>$CLAVE</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>LSArchitecturePriority</key><array><string>arm64</string></array>
<key>CFBundleDevelopmentRegion</key><string>es</string>
<key>LSSupportsGameMode</key><true/>
<key>NSHighResolutionCapable</key><true/>
<key>LSApplicationCategoryType</key><string>public.app-category.games</string>
</dict></plist>
P
codesign -s - --force $T
if pgrep -f "$A/Contents/MacOS/bisagra" >/dev/null; then echo "La aplicación está abierta: ciérrala antes"; exit 1; fi
rm -rf "$A"; mv $T "$A"; codesign --verify --deep --strict "$A"; du -sh "$A"; cat "$A/Contents/Resources/traductor/receta.txt"
