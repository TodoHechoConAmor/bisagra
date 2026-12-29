#!/bin/zsh
# Prepara en publicar/ los archivos de una versión: el .dmg, el .zip de actualizar, version.json y su firma. No sube nada.
# Antes: la versión en VERSION, los cambios en NOVEDADES.txt, compilar.sh y empaquetar.sh.
# PRIVADA: la clave privada (nunca en este repositorio). SRC: otra app. P: otra carpeta. SIN_DMG=1: pruebas.
set -e
W=${0:A:h}; cd $W; A=${SRC:-$W/build/Bisagra.app}; P=${P:-$W/publicar}; : ${PRIVADA:?falta la clave privada}
if [ $(du -sm "$A" | cut -f1) -gt 300 ] || find "$A" \( -iname '*.nds' -o -iname '*.dylib' -o -iname '*.sav' -o -iname 'p_arm*' \) | grep -q .; then echo "Esa aplicación lleva algo del juego: no se publica"; exit 1; fi
if LC_ALL=C grep -rqa "$(id -un)" "$A"; then echo "Esa aplicación lleva rutas de este Mac: no se publica"; exit 1; fi
codesign --verify --deep --strict "$A"
V=$(defaults read "$A/Contents/Info.plist" CFBundleShortVersionString); Z="Bisagra-$V.zip"
rm -rf "$P"; mkdir -p "$P"; ditto -c -k --norsrc --noextattr --keepParent "$A" "$P/$Z"
python3 - "$P" "$V" "$Z" "${NOTAS:-$W/NOVEDADES.txt}" <<'Q'
import sys,json,hashlib
p,v,z,n=sys.argv[1:]; d=open(f'{p}/{z}','rb').read()
json.dump(dict(version=v,archivo=z,bytes=len(d),sha256=hashlib.sha256(d).hexdigest(),macos='14.0',novedades=open(n).read().strip()),open(f'{p}/version.json','w'),ensure_ascii=False,indent=1)
Q
openssl dgst -sha256 -sign "$PRIVADA" -out "$P/version.json.sig" "$P/version.json"
if [ -z "$SIN_DMG" ]; then
  T=$(mktemp -d); mkdir $T/v; ditto --norsrc --noextattr "$A" $T/v/Bisagra.app; ln -s /Applications $T/v/Aplicaciones
  hdiutil create -quiet -volname Bisagra -srcfolder $T/v -fs HFS+ -format ULMO "$P/Bisagra-$V.dmg"; rm -rf $T
fi
ls -lh "$P"
