#!/bin/zsh
# Añade a publicar/ los archivos de Windows de una versión: el instalador, el .zip (para actualizar, o para llevar), y
# windows.json con su firma. No sube nada. PRIVADA, P y NOTAS: como en publicar.sh. SRC: otra carpeta de la app.
set -e
W=${0:A:h}; cd $W; A=${SRC:-$W/build/Windows/Bisagra}; P=${P:-$W/publicar}; : ${PRIVADA:?falta la clave privada}
[ -f "$A/Bisagra.exe" ] || { echo "No está la aplicación en $A"; exit 1; }
if [ $(du -sm "$A" | cut -f1) -gt 400 ] || find "$A" \( -iname '*.nds' -o -iname '*.dll' -o -iname '*.sav' -o -iname 'p_arm*' \) | grep -q .; then echo "Esa aplicación lleva algo del juego: no se publica"; exit 1; fi
if LC_ALL=C grep -rqa "$(id -un)" "$A" build/win/instalador.exe; then echo "Esa aplicación lleva rutas de este Mac: no se publica"; exit 1; fi
mkdir -p "$P"
python3 - "$A" "$P" "${NOTAS:-$W/NOVEDADES.txt}" build/win/instalador.exe <<'Q'
import sys,json,hashlib,zipfile,os,struct
a,p,n,inst=sys.argv[1:]; v=json.load(open(a+'/datos.json'))['version']; z=f'Bisagra-{v}-windows.zip'
with zipfile.ZipFile(f'{p}/{z}','w',zipfile.ZIP_DEFLATED,compresslevel=9) as o:
    for d,ds,fs in os.walk(a):
        ds.sort()
        for f in sorted(fs):
            q=d+'/'+f; i=zipfile.ZipInfo('Bisagra/'+os.path.relpath(q,a),(2026,1,1,0,0,0)); i.compress_type=zipfile.ZIP_DEFLATED; i.external_attr=0o644<<16
            o.writestr(i,open(q,'rb').read())
d=open(f'{p}/{z}','rb').read()
json.dump(dict(version=v,archivo=z,bytes=len(d),sha256=hashlib.sha256(d).hexdigest(),windows='10.0.18362',novedades=open(n).read().strip()),open(f'{p}/windows.json','w'),ensure_ascii=False,indent=1)
open(f'{p}/Bisagra-{v}-instalador.exe','wb').write(open(inst,'rb').read()+d+v.encode().ljust(16,b'\0')+struct.pack('<Q',len(d))+b'BISAGRA1')
Q
openssl dgst -sha256 -sign "$PRIVADA" -out "$P/windows.json.sig" "$P/windows.json"
ls -lh "$P"
