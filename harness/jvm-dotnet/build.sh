#!/bin/sh
# Builds the JVM and .NET tz-conformance harnesses from pinned inputs.
#   JDK:      Eclipse Temurin 25.0.5.1+2 (linux x64), sha256-verified, into vendor/ (no system install)
#   java:     TzHarness.java compiled with --release 8 -> bin/java/ (runs on Temurin 25 and system JRE 8)
#   .NET:     SDK 10.0.301 (global.json), NodaTime [3.3.7] exact, packages.lock.json (locked restore)
#             -> bin/dotnet/
# Single-core, nice'd.
set -eu
cd "$(dirname "$0")"
HERE=$(pwd)

JDK_VER=25.0.5.1+2
JDK_URL="https://github.com/adoptium/temurin25-binaries/releases/download/jdk-25.0.5.1%2B2/OpenJDK25U-jdk_x64_linux_hotspot_25.0.5.1_2.tar.gz"
JDK_SHA=760f91b22c3efc9bd1b64ff950598231be82928cc807e30691a0e7a2995a62c0
JDK_DIR="$HERE/vendor/jdk-$JDK_VER"

if [ ! -x "$JDK_DIR/bin/javac" ]; then
    mkdir -p vendor/dl
    TGZ="vendor/dl/temurin-$JDK_VER.tar.gz"
    if [ ! -f "$TGZ" ] || ! echo "$JDK_SHA  $TGZ" | sha256sum -c --quiet - 2>/dev/null; then
        curl -fsSL -o "$TGZ.part" "$JDK_URL"
        mv "$TGZ.part" "$TGZ"
    fi
    echo "$JDK_SHA  $TGZ" | sha256sum -c --quiet -
    rm -rf vendor/extract && mkdir -p vendor/extract
    nice -n 19 tar -xzf "$TGZ" -C vendor/extract
    rm -rf "$JDK_DIR"
    mv vendor/extract/jdk-$JDK_VER "$JDK_DIR"
    rmdir vendor/extract
fi

rm -rf bin/java && mkdir -p bin/java
nice -n 19 "$JDK_DIR/bin/javac" -J-XX:ActiveProcessorCount=1 --release 8 -Xlint:-options \
    -d bin/java java/src/TzHarness.java

# launcher scripts (impls.json points at these)
cat > bin/java-temurin25 <<EOS
#!/bin/sh
exec "$JDK_DIR/bin/java" -XX:ActiveProcessorCount=1 -XX:+UseSerialGC -Xss4m -cp "$HERE/bin/java" TzHarness "\$@"
EOS
cat > bin/java-system8 <<EOS
#!/bin/sh
exec "\${SYSTEM_JAVA8:-/usr/lib/jvm/java-8-openjdk/jre/bin/java}" -XX:ActiveProcessorCount=1 -XX:+UseSerialGC -cp "$HERE/bin/java" TzHarness "\$@"
EOS
cat > bin/java-system26 <<EOS
#!/bin/sh
exec "\${SYSTEM_JAVA26:-/usr/lib/jvm/java-26-openjdk/bin/java}" -XX:ActiveProcessorCount=1 -XX:+UseSerialGC -cp "$HERE/bin/java" TzHarness "\$@"
EOS
chmod +x bin/java-temurin25 bin/java-system8 bin/java-system26

export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1
cd dotnet
if [ -f packages.lock.json ]; then LOCK="--locked-mode"; else LOCK=""; fi
nice -n 19 dotnet restore $LOCK -m:1 --disable-parallel
nice -n 19 dotnet publish -c Release --no-restore -m:1 -o "$HERE/bin/dotnet" -p:UseSharedCompilation=false
cd "$HERE"
echo "build ok"
