#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Compila y firma Lumo Móvil sin Android Studio.
# Necesita: java, aapt2, dalvik-exchange (dx) o d8, zipalign, apksigner y un android.jar (plataforma 34).
set -euo pipefail
cd "$(dirname "$0")"
PLATAFORMA="${ANDROID_JAR:?Indica la ruta de android.jar en la variable ANDROID_JAR}"
S=salida; rm -rf $S; mkdir -p $S/{clases,gen,dex}
aapt2 compile --dir res -o $S/res.zip
aapt2 link -o $S/base.apk -I "$PLATAFORMA" --manifest AndroidManifest.xml --java $S/gen $S/res.zip --min-sdk-version 29 --target-sdk-version 34
javac -nowarn -encoding UTF-8 --release 8 -Xlint:-options -cp "$PLATAFORMA" -d $S/clases $(find src $S/gen -name '*.java') 2>&1 | grep -v -E '^(Picked up|Note:)' || true
[ -f $S/clases/org/lumo/movil/Principal.class ] || { echo "No compiló"; exit 1; }
if command -v d8 >/dev/null; then d8 --release --min-api 29 --lib "$PLATAFORMA" --output $S/dex $(find $S/clases -name '*.class')
else dalvik-exchange --dex --min-sdk-version=26 --output=$S/dex/classes.dex $S/clases; fi
cp $S/base.apk $S/junto.apk; (cd $S/dex && zip -q ../junto.apk classes.dex)
zipalign -f -p 4 $S/junto.apk $S/alineado.apk
[ -f firma.jks ] || keytool -genkeypair -keystore firma.jks -storepass lumo-movil -keypass lumo-movil -alias lumo -keyalg RSA -keysize 3072 -validity 20000 -dname "CN=Lumo Movil" 2>/dev/null
apksigner sign --ks firma.jks --ks-pass pass:lumo-movil --key-pass pass:lumo-movil --min-sdk-version 29 --v2-signing-enabled true --v3-signing-enabled true --out lumo-movil.apk $S/alineado.apk
apksigner verify --min-sdk-version 29 -v lumo-movil.apk | grep -E 'Verifies|v[23] scheme'
ls -l lumo-movil.apk
