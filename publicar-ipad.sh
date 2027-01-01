#!/bin/zsh
# Añade a publicar/ los archivos de iPad de una versión: el .ipa sin juego, y ipad.json con su firma. No sube nada.
# PRIVADA, P y NOTAS: como en publicar.sh. SRC: otro .ipa.
set -e
W=${0:A:h}; cd $W; A=${SRC:-$W/build/Bisagra.ipa}; P=${P:-$W/publicar}; : ${PRIVADA:?falta la clave privada}
T=$(mktemp -d); trap "rm -rf $T" EXIT; unzip -q $A -d $T; B=$T/Payload/Bisagra.app
if [ $(du -sm $T | cut -f1) -gt 50 ] || [ -e $B/Frameworks ] || find $T \( -iname '*.nds' -o -iname '*.dylib' -o -iname '*.sav' -o -iname 'p_arm*' \) | grep -q .; then echo "Ese .ipa lleva algo del juego: no se publica"; exit 1; fi
if [ -e $B/embedded.mobileprovision ] || [ -e $B/_CodeSignature ]; then echo "Ese .ipa va firmado con una cuenta: no se publica"; exit 1; fi
if LC_ALL=C grep -rqa "$(id -un)" $T; then echo "Ese .ipa lleva rutas de este Mac: no se publica"; exit 1; fi
mkdir -p "$P"
python3 - $A "$P" "${NOTAS:-$W/NOVEDADES.txt}" $B/datos.json <<'Q'
import sys,json,hashlib
a,p,n,j=sys.argv[1:]; v=json.load(open(j))['version']; z=f'Bisagra-{v}.ipa'; d=open(a,'rb').read(); open(f'{p}/{z}','wb').write(d)
json.dump(dict(version=v,archivo=z,bytes=len(d),sha256=hashlib.sha256(d).hexdigest(),ipados='17.0',novedades=open(n).read().strip()),open(f'{p}/ipad.json','w'),ensure_ascii=False,indent=1)
Q
openssl dgst -sha256 -sign "$PRIVADA" -out "$P/ipad.json.sig" "$P/ipad.json"
ls -lh "$P"
