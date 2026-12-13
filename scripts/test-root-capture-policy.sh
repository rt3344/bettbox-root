#!/usr/bin/env bash
# Host regression for ROOT capture fallback order, effective-backend tracking
# and live access-control reload gating.
#
# Compiles the real RootCapturePolicy.kt against a patched checkout
# (BETTBOX_SRC, work/Bettbox-*, or the CI build tree). No device, root or
# network is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
POLICY_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootCapturePolicy.kt
VPN_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/VpnPlugin.kt
KOTLIN_TEST=$REPO_DIR/scripts/tests/RootCapturePolicyTest.kt
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

if ! command -v kotlinc >/dev/null 2>&1; then
  echo "test-root-capture-policy: kotlinc not found; skipping" >&2
  exit 0
fi

SRC=${BETTBOX_SRC:-}
if [ -z "$SRC" ]; then
  for candidate in "$REPO_DIR"/work/Bettbox-* "$REPO_DIR"/work/*/Bettbox-*; do
    if [ -f "$candidate/$POLICY_REL" ]; then
      SRC=$candidate
      break
    fi
  done
fi
if [ -z "$SRC" ] || [ ! -f "$SRC/$POLICY_REL" ]; then
  echo "test-root-capture-policy: patched source tree not found (run scripts/build.sh or set BETTBOX_SRC)" >&2
  exit 1
fi

kotlinc -include-runtime -d "$TMP/policy-test.jar" \
  "$SRC/$POLICY_REL" "$KOTLIN_TEST"
java -jar "$TMP/policy-test.jar"

# The pure policy decides *whether* to swap. This pins the *wiring*: the
# automatic swap must finish even when a later link-property update cancels
# the debounced check, otherwise the capture layer can be left half-replaced
# (old backend stopped, new one not installed). Host tests cannot drive the
# Android lifecycle, so assert the call relationship in the real source.
if [ ! -f "$SRC/$VPN_REL" ]; then
  echo "test-root-capture-policy: VpnPlugin.kt not found under $SRC" >&2
  exit 1
fi
python3 - "$SRC/$VPN_REL" <<'PY'
import re
import sys

path = sys.argv[1]
src = open(path, encoding="utf-8").read()
start = src.find("private fun scheduleRootNetworkCheck()")
if start < 0:
    sys.exit("VpnPlugin: scheduleRootNetworkCheck not found")
end = src.find("\n    private fun ", start + 10)
body = src[start : end if end >= 0 else len(src)]
if not re.search(r"withContext\(NonCancellable\)\s*\{\s*switchRootBackend\(", body):
    sys.exit("VpnPlugin: automatic backend swap is not cancellation-safe")
if "RootCapturePolicy.requiresIpv4ForTcp(current.rootModeType)" not in body:
    sys.exit("VpnPlugin: network re-check does not cover all IPv4-TCP-only backends")
print("VpnPlugin: automatic backend swap runs under NonCancellable")
PY
