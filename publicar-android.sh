#!/bin/zsh
# Añade a publicar/ los archivos de Android de una versión: el .apk, y android.json con su firma. No sube nada.
# PRIVADA, P y NOTAS: como en publicar.sh. SRC: otro .apk. Con PRUEBAS=1 vale uno firmado con la llave de pruebas.
set -e
W=${0:A:h}; cd $W; A=${SRC:-$W/build/Bisagra.apk}; P=${P:-$W/publicar}; : ${PRIVADA:?falta la clave privada}
SDK=${ANDROID_SDK:-$HOME/Library/Android/sdk}; BT=$(ls -d $SDK/build-tools/* | sort -V | tail -1)
export JAVA_HOME=${JAVA_HOME:-$(/usr/libexec/java_home -v 17+)}
F=$($BT/apksigner verify --min-sdk-version 29 --print-certs $A)
[ -n "$PRUEBAS" ] || { echo $F | grep -q "CN=Bisagra" || { echo "Ese .apk no lleva la firma de la app: no se publica"; exit 1; }
  if $BT/aapt2 dump badging $A | grep -q application-debuggable; then echo "Ese .apk es de pruebas: no se publica"; exit 1; fi; }
T=$(mktemp -d); unzip -q $A -d $T; mkdir $T/tr; unzip -q $T/assets/traductor.zip -d $T/tr
if [ $(du -sm $T | cut -f1) -gt 300 ] || find $T \( -iname '*.nds' -o -iname 'juego*.so' -o -iname '*.sav' -o -iname 'p_arm*' \) | grep -q .; then echo "Ese .apk lleva algo del juego: no se publica"; rm -rf $T; exit 1; fi
if LC_ALL=C grep -rqa "$(id -un)" $T; then echo "Ese .apk lleva rutas de este Mac: no se publica"; rm -rf $T; exit 1; fi
mkdir -p "$P"
python3 - $A "$P" "${NOTAS:-$W/NOVEDADES.txt}" $T/assets/datos.json <<'Q'
import sys,json,hashlib
a,p,n,j=sys.argv[1:]; v=json.load(open(j))['version']; z=f'Bisagra-{v}.apk'; d=open(a,'rb').read(); open(f'{p}/{z}','wb').write(d)
json.dump(dict(version=v,archivo=z,bytes=len(d),sha256=hashlib.sha256(d).hexdigest(),android=29,novedades=open(n).read().strip()),open(f'{p}/android.json','w'),ensure_ascii=False,indent=1)
Q
rm -rf $T; openssl dgst -sha256 -sign "$PRIVADA" -out "$P/android.json.sig" "$P/android.json"
ls -lh "$P"
