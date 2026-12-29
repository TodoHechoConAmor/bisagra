#!/bin/zsh
# Hace build/Bisagra.apk con lo que ha dejado compilar-android.sh. DEST, VER, ENLACE y CLAVE: como en empaquetar.sh.
# LLAVE: el almacén .p12 con la firma de la app (y su contraseña en LLAVE.txt); Android solo actualiza si es siempre la
# misma, así que no se puede perder. Sin ella, o con DEPURA=1, se firma con una de pruebas.
set -e
W=${0:A:h}; cd $W; A=${DEST:-$W/build/Bisagra.apk}; VER=${VER:-$(cat VERSION)}; T=$(mktemp -d); N=$(cat build/android/ndk.txt); LL=$(echo $N/toolchains/llvm/prebuilt/*)
ENLACE=${ENLACE-$(cat enlace.txt 2>/dev/null || true)}; CLAVE=${CLAVE-$(cat clave-publica.txt 2>/dev/null || true)}
SDK=${ANDROID_SDK:-$HOME/Library/Android/sdk}; BT=$(ls -d $SDK/build-tools/* | sort -V | tail -1); JAR=$SDK/platforms/android-36/android.jar
export JAVA_HOME=${JAVA_HOME:-$(/usr/libexec/java_home -v 17+)}; export PATH=$JAVA_HOME/bin:$PATH
Z=dep/zig-android/ziglang; X=$T/traductor; L=$T/apk/lib/arm64-v8a
mkdir -p $X/include $T/{apk/assets,clases,dex,res} $L
# los programas y las bibliotecas
$LL/bin/llvm-strip --strip-unneeded -o $L/libmain.so build/android/libmain.so
cp $LL/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so $L/; $LL/bin/llvm-strip --strip-unneeded $L/libc++_shared.so
$LL/bin/llvm-strip -o $L/libzig.so $Z/zig; cp build/core/aarch64-linux-android/release/nds-core $L/libnds-core.so; chmod 755 $L/*
# lo que el traductor necesita en archivos sueltos: las cabeceras y los datos
cp nds-nx/ndskit/runtime/arm.h datos/places.txt datos/perfil.txt build/android/apoyo.o build/android/libc.so port/android/exporta.txt $X/; cp -R cxx $X/cxx; cp $Z/lib/include/{stdint.h,stddef.h,__stddef_*.h} $X/include/
(cd $X; find . -exec touch -h -t 202601010000 {} +; find . -type f | sort | zip -qX9 $T/apk/assets/traductor.zip -@)
# la receta: si no cambia nada de esto, vale la traducción que cada uno ya tiene
{ cat nds-nx/core/Cargo.lock nds-nx/core/src/*.rs nds-nx/ndskit/runtime/arm.h datos/*.txt cxx/* port/android/{apoyo.cpp,exporta.txt}; echo zig-0.17.1; sed -n '/void work()/,/^};/p' port/android/preparar.cpp; } | shasum -a 256 | cut -c1-16 > $T/apk/assets/receta.txt
python3 - $T $VER "$ENLACE" "$CLAVE" <<'Q'
import sys,json,glob
from PIL import Image
t,v,e,k=sys.argv[1:]
json.dump(dict(version=v,enlace=e,clave=k),open(t+'/apk/assets/datos.json','w'))
i=Image.open('icono.icns').convert('RGBA').resize((1024,1024)).crop((100,100,924,924)); f=Image.new('RGBA',(432,432),(28,36,58,255)); q=i.resize((330,330),Image.LANCZOS); f.alpha_composite(q,(51,51))
import os; os.makedirs(t+'/res/drawable-xxxhdpi'); f.save(t+'/res/drawable-xxxhdpi/icono.png')
l=[('Bisagra: GPL-3.0','LICENSE'),('Código de otros','TERCEROS.md'),('ndskit','nds-nx/ndskit/LICENSE'),('libslirp','port/melon/libslirp/COPYRIGHT'),('SDL','port/SDL3-3.4.22/LICENSE.txt')]
l+=[('Zig, clang y LLVM',f) for f in sorted(glob.glob('dep/zig-android/*.dist-info/licenses/**',recursive=True)) if os.path.isfile(f)]
open(t+'/apk/assets/licencias.txt','w').write('\n\f\n'.join(n+'\n\n'+open(f,errors='replace').read() for n,f in l))
Q
# Java, recursos y el paquete
IFS=. read a b c <<< $VER; S=port/SDL3-3.4.22/android-project/app/src/main/java
$BT/aapt2 compile --dir port/android/res -o $T/a.zip; $BT/aapt2 compile --dir $T/res -o $T/b.zip
[ -n "$DEPURA" ] && D=(--debug-mode) || D=()
$BT/aapt2 link -o $T/base.apk -I $JAR --manifest port/android/AndroidManifest.xml --java $T/gen --min-sdk-version 29 --target-sdk-version 36 --version-code $((a*10000+b*100+c)) --version-name $VER $D $T/a.zip $T/b.zip
javac -nowarn -Xlint:none -encoding UTF-8 --release 11 -cp $JAR -d $T/clases $S/org/libsdl/app/*.java port/android/java/app/bisagra/*.java $T/gen/app/bisagra/R.java 2>&1 | { grep -v "^Note\|^warning\|^1 warning" || true; }
$BT/d8 --release --min-api 29 --lib $JAR --output $T/dex $(find $T/clases -name '*.class')
cp $T/base.apk $T/x.apk; (cd $T/dex; zip -qX $T/x.apk classes*.dex); (cd $T/apk; find . -type f | sort | sed 's|^\./||' | zip -qX9 $T/x.apk -@)
$BT/zipalign -f 4 $T/x.apk $T/y.apk
if [ -n "$DEPURA" ] || [ -z "$LLAVE" ]; then
  K=build/pruebas.p12; [ -f $K ] || keytool -genkeypair -keystore $K -storetype PKCS12 -storepass pruebas -alias bisagra -keyalg EC -groupname secp256r1 -validity 10000 -dname "CN=Pruebas" 2>/dev/null
  $BT/apksigner sign --ks $K --ks-pass pass:pruebas --out $A $T/y.apk; echo "(firmada con la llave de pruebas)"
else $BT/apksigner sign --ks $LLAVE --ks-pass file:$LLAVE.txt --out $A $T/y.apk; fi
rm -f $A.idsig; $BT/apksigner verify --min-sdk-version 29 $A; ls -lh $A | awk '{print $5}'; cat $T/apk/assets/receta.txt; rm -rf $T
