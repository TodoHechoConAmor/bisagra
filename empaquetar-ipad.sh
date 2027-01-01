#!/bin/zsh
# Hace build/Bisagra.ipa con lo que ha dejado compilar-ipad.sh: sin juego y sin firmar. En el iPad la instala un programa de
# ordenador que la firma con la cuenta de Apple de cada uno (Sideloadly, AltStore…), y el juego se interpreta.
# JUEGO=ruta.nds: copia personal, con ese juego dentro y traducido a código nativo del iPad (build/Bisagra-nativa.ipa). Lleva
# el juego: no se puede repartir. Necesita también compilar.sh, por el traductor.
# SIM=1: para el simulador, sin comprimir (build/ipad-sim/Bisagra.app). VER, ENLACE y CLAVE: como en empaquetar.sh.
set -e
W=${0:A:h}; cd $W; VER=${VER:-$(cat VERSION)}; T=$(mktemp -d); P=$T/Payload/Bisagra.app
ENLACE=${ENLACE-$(cat enlace.txt 2>/dev/null || true)}; CLAVE=${CLAVE-$(cat clave-publica.txt 2>/dev/null || true)}
[ -n "$SIM" ] && { B=build/ipad-sim; S=iphonesimulator; O=arm64-apple-ios17.0-simulator; F=iPhoneSimulator; } || { B=build/ipad; S=iphoneos; O=arm64-apple-ios17.0; F=iPhoneOS; }
K=$(xcrun --sdk $S --show-sdk-path); C=$(xcrun --sdk $S -f clang++)
mkdir -p $P/Frameworks
if [ -n "$JUEGO" ]; then
  [ "$(shasum "$JUEGO" | cut -c1-40)" = 26648dbdbb3cb40d551d75674ac6f9f60ab852c2 ] || { echo "Ese archivo no es el Boundless Black 2 que hace falta"; exit 1; }
  J=build/ipad-juego; N=$(sysctl -n hw.ncpu); R=nds-nx/ndskit/runtime
  I=$({ cat nds-nx/core/Cargo.lock nds-nx/core/src/*.rs $R/arm.h datos/*.txt; echo $O; $C --version; } | shasum -a 256 | cut -c1-16)
  if [ ! -f $J/$I/traduccion.dylib ]; then                   # unos minutos, y solo si ha cambiado algo; se puede cortar y seguir
    X=$J/$I; mkdir -p $X/obj
    [ -f $X/cpp.ok ] || { mkdir -p $X/cpp; build/core/release/nds-core recompile "$JUEGO" --out $X/cpp --jobs $N --entries datos/places.txt --profile datos/perfil.txt > $X/nds-core.log; touch $X/cpp.ok; }
    echo "Compilando el juego…"
    ls -S $X/cpp/*.cpp | while read f; do o=$X/obj/${f:t:r}.o; [ -f $o ] || echo $f $o; done | xargs -P $N -L 1 sh -c \
      "$C -target $O -isysroot $K -I$R -std=c++20 -O1 -w -fexceptions -DNDS_NO_DEBUG -D__builtin_aarch64_crc32x=__builtin_arm_crc32d -D__builtin_aarch64_crc32b=__builtin_arm_crc32b -c \$0 -o \$1.part && mv \$1.part \$1"
    ls $X/obj/*.o > $X/lista; $C -target $O -isysroot $K -bundle -bundle_loader $B/bisagra -filelist $X/lista -o $X/t; strip -x $X/t; mv $X/t $X/traduccion.dylib
  fi
  cp $J/$I/traduccion.dylib $P/Frameworks/; cp -c "$JUEGO" $P/juego.nds
else rmdir $P/Frameworks; fi
cp $B/bisagra $P/Bisagra; strip -x $P/Bisagra
python3 - $P $VER "$ENLACE" "$CLAVE" $F <<'Q'
import sys,json,plistlib,subprocess
from PIL import Image
p,v,e,k,f=sys.argv[1:]
json.dump(dict(version=v,enlace=e,clave=k),open(p+'/datos.json','w'))
i=Image.open('icono.icns').convert('RGBA').resize((1024,1024)).crop((100,100,924,924))
for n,t in (('Icono76x76@2x~ipad',152),('Icono83.5x83.5@2x~ipad',167),('Icono40x40@2x~ipad',80)):
    q=Image.new('RGBA',(1024,1024),(28,36,58,255)); q.alpha_composite(i.resize((1024,1024),Image.LANCZOS)); q.convert('RGB').resize((t,t),Image.LANCZOS).save(f'{p}/{n}.png')
l=[('Bisagra: GPL-3.0','LICENSE'),('Código de otros','TERCEROS.md'),('ndskit','nds-nx/ndskit/LICENSE'),('libslirp','port/melon/libslirp/COPYRIGHT'),('SDL','port/SDL3-3.4.22/LICENSE.txt')]
open(p+'/licencias.txt','w').write('\n\f\n'.join(n+'\n\n'+open(x,errors='replace').read() for n,x in l))
giro=['UIInterfaceOrientation'+x for x in('Portrait','PortraitUpsideDown','LandscapeLeft','LandscapeRight')]
plistlib.dump(dict(CFBundleExecutable='Bisagra',CFBundleIdentifier='app.bisagra.ipad',CFBundleName='Bisagra',CFBundleDisplayName='Bisagra',CFBundlePackageType='APPL',CFBundleInfoDictionaryVersion='6.0',
  CFBundleShortVersionString=v,CFBundleVersion=v,CFBundleDevelopmentRegion='es',CFBundleSupportedPlatforms=[f],MinimumOSVersion='17.0',LSRequiresIPhoneOS=True,UIDeviceFamily=[2],UIRequiredDeviceCapabilities=['arm64'],
  DTPlatformName=f.lower(),DTSDKName=f.lower()+subprocess.check_output(['xcrun','--sdk',f.lower(),'--show-sdk-version'],text=True).strip(),UILaunchScreen=dict(UIColorName=''),UISupportedInterfaceOrientations=giro,UIStatusBarHidden=True,
  UIApplicationSupportsIndirectInputEvents=True,LSApplicationCategoryType='public.app-category.games',GCSupportsControllerUserInteraction=True,
  NSPhotoLibraryAddUsageDescription='Para guardar las capturas de pantalla que hagas desde el menú.',
  CFBundleIcons={'CFBundlePrimaryIcon':dict(CFBundleIconFiles=['Icono76x76','Icono83.5x83.5','Icono40x40'])},**{'CFBundleIcons~ipad':{'CFBundlePrimaryIcon':dict(CFBundleIconFiles=['Icono76x76','Icono83.5x83.5','Icono40x40'])}}),open(p+'/Info.plist','wb'))
Q
if [ -n "$SIM" ]; then
  [ -f $P/Frameworks/traduccion.dylib ] && codesign -s - --force $P/Frameworks/traduccion.dylib; codesign -s - --force $P; rm -rf $B/Bisagra.app; mv $P $B/Bisagra.app; du -sh $B/Bisagra.app
else
  A=${DEST:-$W/build/Bisagra${JUEGO:+-nativa}.ipa}; rm -f $A; (cd $T; zip -qry $A Payload); ls -lh $A | awk '{print $5}'
fi
rm -rf $T
