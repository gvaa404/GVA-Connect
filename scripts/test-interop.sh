#!/usr/bin/env bash
# Compile the phone's transport on the host and connect to an isolated Qt process.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
mkdir -p build/android-tools
jar="$PWD/build/android-tools/json-20240303.jar"
if [[ ! -f "$jar" ]]; then
    curl --fail --location --retry 2 'https://repo.maven.apache.org/maven2/org/json/json/20240303/json-20240303.jar' -o "$jar"
fi
echo "3cf6cd6892e32e2b4c1c39e0f52f5248a2f5b37646fdfbb79a66b46b618414ed  $jar" | sha256sum --check -
cmake -S linux -B build/Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build/Debug --target gva-interop-host --parallel 2
work=$(mktemp -d "$PWD/build/interop.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export GVA_TEST_PASSWORD=$(openssl rand -hex 32)
keytool -genkeypair -alias client -keyalg EC -groupname secp256r1 -sigalg SHA256withECDSA \
    -dname CN=gva-connect.local -validity 2 -storetype PKCS12 -keystore "$work/identity.p12" \
    -storepass:env GVA_TEST_PASSWORD -noprompt
javac --release 17 -Xlint:all -Werror -cp "$jar" -d "$work" android/app/src/main/java/org/gvaconnect/glp/*.java \
    android/app/src/test/java/org/gvaconnect/glp/Vectors.java tests/interop/Interop.java
java -cp "$work:$jar:shared/test-vectors" Interop build/Debug/gva-interop-host "$work/identity.p12"
