#!/usr/bin/env bash
# Read-only diagnostics. Exit status reflects the desktop build prerequisites.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
linux=ready
android=ready
report() { printf '%-14s %-22s %s\n' "$1" "$2" "$3"; }
at_least() { [[ $(printf '%s\n' "$1" "$2" | sort -V | head -1) == "$2" ]]; }
tool() {
    local role=$1 name=$2 min=${3:-} arg=${4:---version} value version
    if ! command -v "$name" >/dev/null; then
        report missing "$name" "$role"
    elif value=$("$name" "$arg" 2>&1); then
        value=${value%%$'\n'*}
        version=$(grep -oE '[0-9]+(\.[0-9]+)+' <<<"$value" | head -1 || true)
        if [[ -z $min ]] || { [[ -n $version ]] && at_least "$version" "$min"; }; then
            report installed "$name" "$value"
            return
        fi
        report incompatible "$name" "$value (need >= $min)"
    else
        report unavailable "$name" "$role"
    fi
    case $role in linux) linux=blocked;; android) android=blocked;; esac
}
library() {
    local role=$1 name=$2 min=$3 value
    if ! value=$(pkg-config --modversion "$name" 2>/dev/null); then
        report missing "$name" "$role"
    elif at_least "$value" "$min"; then
        report installed "$name" "$value"
        return
    else
        report incompatible "$name" "$value (need >= $min)"
    fi
    if [[ $role == linux ]]; then linux=blocked; fi
}
echo "Host $(uname -sm)   ${XDG_CURRENT_DESKTOP:-unknown desktop} / ${XDG_SESSION_TYPE:-unknown session}"
df -h .; free -h
echo 'Desktop build and tests'
tool linux g++ 9
tool linux cmake 3.21
tool linux ninja 1.10
tool linux pkg-config
for qt in Core Gui Widgets Network Test Concurrent; do library linux "Qt6$qt" 6.4; done
library linux openssl 3.0
library linux libqrencode 4
echo 'Optional desktop integrations and tooling'
for name in mpv scrcpy avahi-browse git dpkg-deb; do tool optional "$name"; done
tool optional ffmpeg '' -version
tool optional adb '' version
tool optional fastboot
for name in avahi-client sqlite3 nlohmann_json Qt6Multimedia Qt6DBus Qt6Sql Qt6Pdf; do library optional "$name" 0; done
avahi=$(systemctl is-active avahi-daemon 2>/dev/null || true)
report service avahi-daemon "${avahi:-unknown (system bus unavailable)}"
echo 'Android build'
tool android java 17
tool android javac 17
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}
if [[ ! -d $sdk && -d /usr/lib/android-sdk ]]; then sdk=/usr/lib/android-sdk; fi
echo "SDK candidate $sdk"
for file in platforms/android-35/android.jar build-tools/35.0.0/aapt2; do
    if [[ -f "$sdk/$file" ]]; then report installed "$file" ''; else report missing "$file" android; android=blocked; fi
done
if [[ -x "$sdk/cmdline-tools/latest/bin/sdkmanager" ]]; then
    report installed sdkmanager "$sdk/cmdline-tools/latest/bin"
else
    tool optional sdkmanager
fi
if [[ -x android/gradlew && -f android/gradle/wrapper/gradle-wrapper.jar ]]; then
    report installed Gradle wrapper android
else
    report missing 'Gradle wrapper' 'planned in Phase 4'
    android=blocked
fi
echo "Linux build: $linux"
echo "Android build: $android"
[[ $linux == ready ]]
