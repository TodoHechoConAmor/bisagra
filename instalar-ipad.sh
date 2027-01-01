#!/bin/zsh
# Instala en el iPad conectado a este Mac la copia que deja empaquetar-ipad.sh, firmada con tu cuenta de Apple.
#   ./instalar-ipad.sh [archivo.ipa]        (si no se dice, build/Bisagra-nativa.ipa)
# Antes: la cuenta puesta en Xcode (Ajustes > Cuentas), el iPad conectado por cable, desbloqueado y con «Confiar», y en él
# Ajustes > Privacidad y seguridad > Modo de desarrollador. Registra en tu cuenta ese iPad y el identificador de la app.
# Dura un año con una cuenta de desarrollador de pago y 7 días con una gratuita; repetirlo no toca la partida.
# EQUIPO: el identificador del equipo, si hay varios. ID: otro identificador para la app.
set -e
W=${0:A:h}; cd $W; A=${1:-build/Bisagra-nativa.ipa}; T=$(mktemp -d); trap "rm -rf $T" EXIT
[ -f $A ] || { echo "Falta $A: hazlo con empaquetar-ipad.sh"; exit 1; }
xcrun devicectl list devices --json-output $T/d.json >/dev/null
D=$(python3 -c "
import json,sys
for d in json.load(open(sys.argv[1]))['result']['devices']:
    h=d.get('hardwareProperties',{})
    if h.get('reality')=='physical' and h.get('deviceType')=='iPad' and d.get('connectionProperties',{}).get('pairingState')=='paired': print(h['udid']); break" $T/d.json)
[ -n "$D" ] || { echo "No hay ningún iPad conectado. Conéctalo por cable, desbloquéalo y toca «Confiar»."; exit 1; }
EQUIPO=${EQUIPO:-$(security find-certificate -c "Apple Development" -p 2>/dev/null | openssl x509 -noout -subject -nameopt multiline 2>/dev/null | sed -n 's/.*organizationalUnitName *= *//p' | head -1)}
[ -n "$EQUIPO" ] || { echo "No hay ninguna cuenta de Apple en Xcode (Ajustes > Cuentas)."; exit 1; }
ID=${ID:-app.bisagra.ipad.${EQUIPO:l}}
# el permiso para este iPad lo pide Xcode: con una app vacía que lleva el mismo identificador
mkdir -p $T/v/V.xcodeproj; echo 'int main() { return 0; }' > $T/v/main.c
cat > $T/v/V.xcodeproj/project.pbxproj <<P
// !\$*UTF8*\$!
{ archiveVersion = 1; classes = {}; objectVersion = 56; rootObject = P; objects = {
F = { isa = PBXFileReference; lastKnownFileType = sourcecode.c.c; path = main.c; sourceTree = "<group>"; };
O = { isa = PBXFileReference; explicitFileType = wrapper.application; path = V.app; sourceTree = BUILT_PRODUCTS_DIR; };
B = { isa = PBXBuildFile; fileRef = F; };
G = { isa = PBXGroup; children = (F, O); sourceTree = "<group>"; };
S = { isa = PBXSourcesBuildPhase; buildActionMask = 2147483647; files = (B); runOnlyForDeploymentPostprocessing = 0; };
C = { isa = XCBuildConfiguration; name = Release; buildSettings = { SDKROOT = iphoneos; PRODUCT_NAME = V; PRODUCT_BUNDLE_IDENTIFIER = "$ID"; GENERATE_INFOPLIST_FILE = YES; TARGETED_DEVICE_FAMILY = 2; IPHONEOS_DEPLOYMENT_TARGET = 17.0; CODE_SIGN_STYLE = Automatic; DEVELOPMENT_TEAM = "$EQUIPO"; }; };
L = { isa = XCConfigurationList; buildConfigurations = (C); defaultConfigurationName = Release; };
T = { isa = PBXNativeTarget; name = V; productName = V; productType = "com.apple.product-type.application"; productReference = O; buildPhases = (S); buildRules = (); dependencies = (); buildConfigurationList = L; };
P = { isa = PBXProject; buildConfigurationList = L; compatibilityVersion = "Xcode 14.0"; mainGroup = G; targets = (T); };
}; }
P
echo "Pidiendo permiso a Apple para este iPad…"
xcodebuild -project $T/v/V.xcodeproj -scheme V -configuration Release -destination "id=$D" -derivedDataPath $T/dd -allowProvisioningUpdates -allowProvisioningDeviceRegistration build > $T/x.log 2>&1 || { grep -E "error:" $T/x.log | sort -u; exit 1; }
V=$(echo $T/dd/Build/Products/Release-iphoneos/V.app)
unzip -q $A -d $T; P=$T/Payload/Bisagra.app
cp $V/embedded.mobileprovision $P/; codesign -d --entitlements $T/e.plist --xml $V 2>/dev/null; plutil -replace CFBundleIdentifier -string $ID $P/Info.plist
Q=$(codesign -dvv $V 2>&1 | sed -n 's/^Authority=//p' | head -1)
[ -f $P/Frameworks/traduccion.dylib ] && codesign -f -s "$Q" $P/Frameworks/traduccion.dylib
codesign -f -s "$Q" --entitlements $T/e.plist $P; codesign --verify --deep --strict $P
echo "Instalando…"; xcrun devicectl device install app --device $D $P >/dev/null
echo "Lista. Si al abrirla el iPad dice que no confía en el desarrollador: Ajustes > General > VPN y gestión de dispositivos."
