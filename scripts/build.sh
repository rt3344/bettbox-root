#!/usr/bin/env bash
# Build a Bettbox ROOT (TUN(ROOT) + TUN2SOCKS + REDIRECT + TPROXY +
# REDIRECT+TPROXY hybrid + BPF2SOCKS) APK from an upstream release tag.
#
# This repository never forks Bettbox. It checks out the requested upstream
# tag into WORK/, applies patches/, builds the root TUN fd helper with the
# NDK, drops in the vendored hev/bpf2socks helpers for the selected ABI(s)
# and builds. Nothing is written back to the upstream checkout.
#
# Environment:
#   TAG                  upstream tag, e.g. v1.20.4 or v1.20.5-pre2
#                        (default: newest upstream release, including
#                        prereleases)
#   ABI                  arm64-v8a (default), armeabi-v7a, x86_64, or
#                        universal (all three ABIs in one APK)
#   STANDARD             true for the upstream "standard" core variant
#                        (easytier/tailscale/zerotier/fake-tcp/gVisor),
#                        false (default) for the regular variant
#   WORK                 scratch directory (default: <repo>/work)
#   DIST                 output directory (default: <repo>/dist)
#   FLUTTER              flutter executable (default: flutter on PATH)
#   DART                 dart executable (default: dart on PATH)
#   JAVA_HOME            required
#   ANDROID_NDK          required, e.g. .../ndk/28.2.13676358
#   CORE_VERSION         version stamped into libmeta (default: TAG minus v)
#   ROOT_REV             root line revision (default: 1); the APK is named
#                        <upstream>-root.<ROOT_REV>-android[-standard]-<abi>
#                        and versionCode is upstream versionCode + ROOT_REV
#   ANDROID_KEYSTORE_BASE64 / ANDROID_KEYSTORE_PASSWORD /
#   ANDROID_KEY_ALIAS / ANDROID_KEY_PASSWORD
#                        required release signing; no debug-key fallback
#
# Examples:
#   TAG=v1.20.4 scripts/build.sh
#   ABI=armeabi-v7a TAG=v1.20.5-pre2 scripts/build.sh
#   ABI=universal STANDARD=true TAG=v1.20.5 scripts/build.sh
#   scripts/build.sh                 # latest upstream release, arm64-v8a
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$REPO_DIR/work}
DIST=${DIST:-$REPO_DIR/dist}
FLUTTER=${FLUTTER:-flutter}
DART=${DART:-dart}
UPSTREAM_URL=${UPSTREAM_URL:-https://github.com/appshubcc/Bettbox.git}
ABI=${ABI:-arm64-v8a}
STANDARD=${STANDARD:-false}
: "${JAVA_HOME:?JAVA_HOME is required}"
: "${ANDROID_NDK:?ANDROID_NDK is required}"
: "${ANDROID_KEYSTORE_BASE64:?ANDROID_KEYSTORE_BASE64 is required (release signing; no debug-key fallback)}"
: "${ANDROID_KEYSTORE_PASSWORD:?ANDROID_KEYSTORE_PASSWORD is required}"
: "${ANDROID_KEY_ALIAS:?ANDROID_KEY_ALIAS is required}"
: "${ANDROID_KEY_PASSWORD:?ANDROID_KEY_PASSWORD is required}"
export JAVA_HOME ANDROID_NDK

case "$ABI" in
  arm64-v8a)
    TARGET_ABIS=(arm64-v8a)
    SETUP_ARCHES=(arm64)
    FLUTTER_PLATFORMS=(android-arm64)
    ;;
  armeabi-v7a)
    TARGET_ABIS=(armeabi-v7a)
    SETUP_ARCHES=(arm)
    FLUTTER_PLATFORMS=(android-arm)
    ;;
  x86_64)
    TARGET_ABIS=(x86_64)
    SETUP_ARCHES=(amd64)
    FLUTTER_PLATFORMS=(android-x64)
    ;;
  universal)
    TARGET_ABIS=(arm64-v8a armeabi-v7a x86_64)
    SETUP_ARCHES=(arm64 arm amd64)
    FLUTTER_PLATFORMS=(android-arm android-arm64 android-x64)
    ;;
  *)
    echo "invalid ABI: $ABI (want arm64-v8a, armeabi-v7a, x86_64, or universal)" >&2
    exit 2
    ;;
esac

case "$STANDARD" in
  true|false) ;;
  *) echo "invalid STANDARD: $STANDARD (want true or false)" >&2; exit 2 ;;
esac

resolve_tag() {
  if [ -n "${TAG:-}" ] && [ "$TAG" != "latest" ]; then
    printf '%s' "$TAG"
    return
  fi
  local tag
  # Follow the newest published release, stable or prerelease. The
  # /releases/latest endpoint omits prereleases.
  tag=$(gh api 'repos/appshubcc/Bettbox/releases?per_page=50' \
    --jq '[.[] | select(.draft | not) | select(.published_at != null)] | sort_by(.published_at) | reverse | .[0].tag_name' \
    2>/dev/null || true)
  if [ -z "$tag" ]; then
    tag=$(curl -fsSL --max-time 20 \
      'https://api.github.com/repos/appshubcc/Bettbox/releases?per_page=50' \
      | python3 -c 'import json, sys
releases = [r for r in json.load(sys.stdin)
            if not r.get("draft") and r.get("published_at")]
releases.sort(key=lambda r: r["published_at"], reverse=True)
print(releases[0]["tag_name"] if releases else "")' 2>/dev/null || true)
  fi
  [ -n "$tag" ] || { echo "cannot resolve latest upstream tag" >&2; exit 1; }
  printf '%s' "$tag"
}

TAG=$(resolve_tag)
VERSION=${TAG#v}
APP_ENV=pre
if [[ "$TAG" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
  APP_ENV=stable
fi
SRC=$WORK/Bettbox-$TAG
mkdir -p "$WORK" "$DIST"

if [ ! -d "$SRC/.git" ]; then
  rm -rf "$SRC"
  git clone --branch "$TAG" --depth 50 "$UPSTREAM_URL" "$SRC"
fi

cd "$SRC"
# The root helper is compiled with $ANDROID_NDK below, while Gradle compiles
# every other native library with its own ndkVersion. A mismatched helper is
# what shipped as root.32 (NDK 27, 4 KB LOAD alignment) and broke TUN(ROOT) on
# 16 KB-page devices, so refuse to build with a different toolchain.
"$REPO_DIR/scripts/check-ndk-match.sh" android

# The marker records the hash of the patch stack that is applied. A reused
# WORK tree can be on an older root revision; applying only "when the marker
# is missing" silently builds the old code under a new ROOT_REV. Compare the
# hash and reset to the upstream tag whenever patches/ changed.
PATCH_HASH=$(cat "$REPO_DIR"/patches/*.patch | sha256sum | cut -d' ' -f1)
PATCH_MARKER=.git/bettbox-root-applied
if [ -f "$PATCH_MARKER" ] && [ "$(cat "$PATCH_MARKER")" = "$PATCH_HASH" ]; then
  echo "patches already applied in $SRC"
else
  if [ -d .git/rebase-apply ]; then
    git am --abort || true
  fi
  git reset --hard "$TAG"
  git am --3way "$REPO_DIR"/patches/*.patch || {
    echo "patch application failed; resolve in $SRC then re-run" >&2
    exit 1
  }
  printf '%s\n' "$PATCH_HASH" > "$PATCH_MARKER"
  # The patch stack changes Dart sources that drive freezed/json_serializable.
  # A reused build_runner cache can keep outputs from the pre-patch tree after
  # the hard reset, and the next build then fails with missing generated
  # fields. Drop the cache with the patch stack so outputs are regenerated.
  rm -rf .dart_tool/build
fi

# Drop native inputs left by a previous build/variant in a reused WORK tree so
# they cannot leak into this APK's ABI set.
rm -rf libclash/android android/app/src/main/jniLibs
mkdir -p android/app/src/main/jniLibs

for abi in "${TARGET_ABIS[@]}"; do
  VENDOR_DIR=$REPO_DIR/vendor/$abi
  VENDOR_LIBS=(
    libhev-socks5-tunnel-cli.so
    libhev-socks5-tproxy-cli.so
    libbpf2socks.so
  )
  mkdir -p "android/app/src/main/jniLibs/$abi"
  for lib in "${VENDOR_LIBS[@]}"; do
    [ -f "$VENDOR_DIR/$lib" ] || { echo "missing $VENDOR_DIR/$lib" >&2; exit 1; }
    cp "$VENDOR_DIR/$lib" "android/app/src/main/jniLibs/$abi/"
  done

  # Build the root TUN fd helper from source with the same NDK as the core.
  HELPER_SRC=$REPO_DIR/helper/root-tun.c
  [ -f "$HELPER_SRC" ] || { echo "missing $HELPER_SRC" >&2; exit 1; }
  case "$abi" in
    arm64-v8a) helper_cc=aarch64-linux-android26-clang ;;
    armeabi-v7a) helper_cc=armv7a-linux-androideabi26-clang ;;
    x86_64) helper_cc=x86_64-linux-android26-clang ;;
    *) echo "unsupported ABI: $abi" >&2; exit 1 ;;
  esac
  HELPER_CC=$(find "$ANDROID_NDK/toolchains/llvm/prebuilt" -maxdepth 3 \
    -name "$helper_cc" | head -1)
  [ -n "$HELPER_CC" ] || { echo "cannot find NDK clang $helper_cc in $ANDROID_NDK" >&2; exit 1; }
  "$HELPER_CC" -O2 -s -fPIE -pie \
    -Wl,-z,max-page-size=16384 \
    -o "android/app/src/main/jniLibs/$abi/libbettbox-root-tunfd.so" \
    "$HELPER_SRC"
done

rm -f android/app/keystore.jks
printf '%s' "$ANDROID_KEYSTORE_BASE64" | base64 -d > android/app/keystore.jks
# Flutter rewrites local.properties between builds and can leave the last
# line without a trailing newline. Appending blindly then glues
# "storePassword=..." onto the previous value and Gradle reports a wrong
# keystore password. Drop our keys and start on a fresh line every time so
# repeated builds reuse the tree safely.
touch android/local.properties
sed -i -e '/^storePassword=/d' -e '/^keyAlias=/d' -e '/^keyPassword=/d' \
  android/local.properties
printf '\n' >> android/local.properties
cat >> android/local.properties <<EOF
storePassword=$ANDROID_KEYSTORE_PASSWORD
keyAlias=$ANDROID_KEY_ALIAS
keyPassword=$ANDROID_KEY_PASSWORD
EOF
chmod 600 android/app/keystore.jks

"$FLUTTER" pub get
"$DART" run build_runner build --delete-conflicting-outputs
"$DART" run intl_utils:generate

CORE_VERSION=${CORE_VERSION:-$VERSION}
export CORE_VERSION
ROOT_REV=${ROOT_REV:-1}
case "$ROOT_REV" in
  ''|*[!0-9]*|0) echo "invalid ROOT_REV: $ROOT_REV" >&2; exit 2 ;;
esac
export BETTBOX_ROOT_REV="$ROOT_REV"

setup_args=()
if [ "$STANDARD" = "true" ]; then
  setup_args+=(--standard)
fi
for arch in "${SETUP_ARCHES[@]}"; do
  "$DART" run setup.dart android --arch "$arch" "${setup_args[@]}" --out core
done

# Flutter's Gradle plugin rewrites defaultConfig.ndk.abiFilters in
# afterEvaluate with every ABI Flutter supports. This property makes the
# plugin leave the patch's env-selected abiFilters in place.
#
# Pass the release tag's version as the build name. Upstream keeps the same
# pubspec version (1.20.5+...) for prerelease tags, so relying on pubspec
# would label v1.20.5-pre2 as 1.20.5 and collide with the final release.
ABI_FILTERS=$(IFS=,; echo "${TARGET_ABIS[*]}")
PLATFORMS=$(IFS=,; echo "${FLUTTER_PLATFORMS[*]}")
export BETTBOX_ABI_FILTERS="$ABI_FILTERS"
flutter_args=(
  build apk --release
  --target-platform "$PLATFORMS"
  --no-pub
  --build-name="$VERSION"
  --android-project-arg=disable-abi-filtering=true
  --dart-define=APP_ENV="$APP_ENV"
)
if [ "$STANDARD" = "true" ]; then
  flutter_args+=(--dart-define=APP_STANDARD=true)
fi
"$FLUTTER" "${flutter_args[@]}"

# Android 15 can run with 16 KB pages; a library linked with the 4 KB default
# is rejected at load/exec time. NDK 27 still defaults to 4 KB, so the helper
# compile above pins 16384 and this gate catches any dependency that regresses.
"$REPO_DIR/scripts/check-apk-align.sh" \
  build/app/outputs/flutter-apk/app-release.apk

# Full release checklist (identity, exact ABI set, v2, zipalign, 16 KB ELF,
# root helpers for every packaged ABI). The build fails here instead of the
# publish step.
"$REPO_DIR/scripts/verify-apk.sh" --abis "$ABI_FILTERS" \
  build/app/outputs/flutter-apk/app-release.apk

VARIANT=android
if [ "$STANDARD" = "true" ]; then
  VARIANT=android-standard
fi
APK_NAME=Bettbox-${VERSION}-root.${ROOT_REV}-${VARIANT}-${ABI}.apk
cp build/app/outputs/flutter-apk/app-release.apk "$DIST/$APK_NAME"
(cd "$DIST" && sha256sum "$APK_NAME" > "$APK_NAME.sha256")
echo "APK: $DIST/$APK_NAME"
