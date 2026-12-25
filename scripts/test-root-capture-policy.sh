#!/usr/bin/env bash
# Host regression for ROOT capture fallback order, effective-backend tracking,
# live access-control reload gating and dead-capture recovery.
#
# Compiles the real RootCapturePolicy.kt against a patched checkout
# (BETTBOX_SRC, work/Bettbox-*, or the CI build tree). No device, root or
# network is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
POLICY_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootCapturePolicy.kt
VPN_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/VpnPlugin.kt
ROOT_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootPlugin.kt
KOTLIN_TEST=$REPO_DIR/scripts/tests/RootCapturePolicyTest.kt
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

if ! command -v kotlinc >/dev/null 2>&1; then
  echo "test-root-capture-policy: kotlinc not found; skipping" >&2
  exit 0
fi

SRC=${BETTBOX_SRC:-}
if [ -z "$SRC" ]; then
  best_mtime=-1
  while IFS= read -r file; do
    [ -f "$file" ] || continue
    candidate=${file%/"$POLICY_REL"}
    mtime=$(stat -c %Y "$file" 2>/dev/null || echo 0)
    if [ "$mtime" -gt "$best_mtime" ]; then
      best_mtime=$mtime
      SRC=$candidate
    fi
  done < <(find "$REPO_DIR/work" -type f -path "*/$POLICY_REL" 2>/dev/null)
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
for rel in "$VPN_REL" "$ROOT_REL"; do
  if [ ! -f "$SRC/$rel" ]; then
    echo "test-root-capture-policy: $rel not found under $SRC" >&2
    exit 1
  fi
done
python3 - "$SRC/$VPN_REL" "$SRC/$ROOT_REL" <<'PY'
import re
import sys


def body_of(source, signature):
    start = source.find(signature)
    if start < 0:
        sys.exit(f"source: {signature} not found")
    rest = source[start + len(signature):]
    match = re.search(r"\n    (?:private |)(?:suspend )?fun ", rest)
    end = start + len(signature)
    if match:
        end += match.start()
    return source[start:end]


vpn = open(sys.argv[1], encoding="utf-8").read()
root = open(sys.argv[2], encoding="utf-8").read()

body = body_of(vpn, "private fun scheduleRootNetworkCheck()")
if not re.search(r"withContext\(NonCancellable\)\s*\{\s*switchRootBackend\(", body):
    sys.exit("VpnPlugin: automatic backend swap is not cancellation-safe")
if "RootCapturePolicy.requiresIpv4ForTcp(current.rootModeType)" not in body:
    sys.exit("VpnPlugin: network re-check does not cover all IPv4-TCP-only backends")

# Dead-capture watchdog: the poll must use the helper lifetime token, the
# recovery must go through the pure policy and the shared switch lock, and a
# stop must cancel it.
watchdog = body_of(vpn, "private fun scheduleRootWatchdog()")
for needle in (
    "RootPlugin.isCaptureAlive()",
    "recoverRootCapture()",
    "ROOT_WATCHDOG_INTERVAL_MS",
    "rootRecoveryTried.clear()",
):
    if needle not in watchdog:
        sys.exit(f"VpnPlugin: watchdog is missing {needle}")
recovery = body_of(vpn, "private suspend fun recoverRootCapture()")
for needle in (
    "backendSwitchLock.withLock",
    "RootCapturePolicy.recoveryOrder(",
    "applyRootCapture(",
    "RootPlugin.isCaptureAlive()",
):
    if needle not in recovery:
        sys.exit(f"VpnPlugin: recovery is missing {needle}")
stop = body_of(vpn, "fun handleStop(")
for needle in (
    "captureEpoch.incrementAndGet()",
    "cancelSessionJobs(cancelStart = true)",
    "teardownRuntime()",
):
    if needle not in stop:
        sys.exit(f"VpnPlugin: handleStop is missing {needle}")
if vpn.count("scheduleRootWatchdog()") < 3:
    sys.exit("VpnPlugin: watchdog is not scheduled after start and switches")

alive = body_of(root, "fun isCaptureAlive()")
for needle in (
    "tunHelper?.isAlive",
    "hybridHelper?.isAlive",
    "tproxyHelper?.isAlive",
    "redirHelper?.isAlive",
    "bpf2socksHelper?.isAlive",
    "process?.isAlive",
):
    if needle not in alive:
        sys.exit(f"RootPlugin: isCaptureAlive is missing {needle}")
if alive.find("isHybridMode() ->") > alive.find("isRedirMode() ->"):
    sys.exit("RootPlugin: hybrid must be checked before isRedirMode() covers it")
if "if (!running) return false" not in alive:
    sys.exit("RootPlugin: isCaptureAlive must not treat a stopped capture as a crash")

# Tether-helper watchdog: the local capture can be healthy while every
# tethered client is black-holed, so the poll must go through the pure policy,
# record the attempt before restarting, and restart only the helper.
if "RootCapturePolicy.tetherNeedsRecovery(" not in watchdog:
    sys.exit("VpnPlugin: watchdog does not check for a dead tether helper")
if "RootPlugin.restartTether(running)" not in watchdog:
    sys.exit("VpnPlugin: watchdog does not restart the tether helper")
if watchdog.find("tetherAttemptAt = now") > watchdog.find(
    "RootPlugin.restartTether(running)"
):
    sys.exit("VpnPlugin: tether restart attempt must be throttled before the call")

for accessor in ("fun isTetherEnabled()", "fun isTetherAlive()"):
    if accessor not in root:
        sys.exit(f"RootPlugin: {accessor} is missing")
tether = body_of(root, "suspend fun restartTether(options: VpnOptions): Boolean")
for needle in (
    "lifecycle.withLock",
    "if (!running) return@withContext false",
    "if (!tetherCaptureEnabled()) return@withContext false",
    "if (tetherHelper?.isAlive == true) return@withContext false",
    "startTetherLocked(options)",
):
    if needle not in tether:
        sys.exit(f"RootPlugin: restartTether is missing {needle}")

# A failed tether start leaves root.status behind. Every other backend start
# deletes it before launching; tether must too, otherwise the poll reads the
# stale error immediately and kills the fresh helper before it becomes ready.
start_tether = body_of(
    root, "private suspend fun startTetherLocked(options: VpnOptions): Boolean"
)
if "statusFile.delete()" not in start_tether:
    sys.exit("RootPlugin: startTetherLocked does not clear a stale root.status")
if start_tether.find("statusFile.delete()") > start_tether.find('ProcessBuilder("su"'):
    sys.exit("RootPlugin: startTetherLocked must clear root.status before launching")

# UID resolver lifecycle: every backend that keeps the original client tuple
# must run the root /proc/net resolver on first start, after a live rebuild
# and when resolving a flow. TPROXY is the regression this pins: its IPv4 TCP
# path goes through the core REDIRECT listener, so a rebuild that forgets it
# silently drops per-app attribution.
startup = body_of(vpn, "private suspend fun performStartCore(")
if "RootUidResolver.ensureStarted(" not in startup:
    sys.exit("VpnPlugin: startup does not start the UID resolver")
if "RootCapturePolicy.needsUidResolver(" not in startup:
    sys.exit("VpnPlugin: startup does not use the UID resolver policy")

# Cold start must report a failed selected backend instead of silently
# substituting another capture. Smart resume keeps the fallback order.
if "allowFallback: Boolean = false" not in startup:
    sys.exit("VpnPlugin: performStartCore must default to no cold-start fallback")
if "RootCapturePolicy.startupOrder(" not in startup:
    sys.exit("VpnPlugin: cold start does not use startupOrder")
if "RootCapturePolicy.attemptOrder(preferred)" in startup:
    sys.exit("VpnPlugin: cold start still walks the unconditional fallback order")
if "fallback is disabled on cold start" not in startup:
    sys.exit("VpnPlugin: cold-start failure is not reported")
resume = body_of(vpn, "fun handleSmartResume(options: VpnOptions): Boolean")
if "pendingAllowFallback = true" not in resume:
    sys.exit("VpnPlugin: smart resume lost its fallback flag")
if "pendingSmartResume = true" not in resume:
    sys.exit("VpnPlugin: smart resume lost its resume flag")
rebuilt = body_of(vpn, "private suspend fun applyRootCapture(")
if "RootUidResolver.ensureStarted(" not in rebuilt:
    sys.exit("VpnPlugin: live rebuild does not restart the UID resolver")
if "RootCapturePolicy.needsUidResolver(type)" not in rebuilt:
    sys.exit("VpnPlugin: live rebuild does not use the UID resolver policy")
resolver = body_of(vpn, "private fun resolverProcess(")
if "RootCapturePolicy.needsUidResolver(rootType)" not in resolver:
    sys.exit("VpnPlugin: flow resolver does not use the UID resolver policy")
if resolver.find("uid > 0 ->") > resolver.find("rootCapture ->"):
    sys.exit("VpnPlugin: token-bearing UID hint must win over /proc lookup")

print("VpnPlugin: automatic backend swap runs under NonCancellable")
print("VpnPlugin: dead-capture watchdog recovers through the pure policy")
print("VpnPlugin: watchdog restarts only a dead tether helper, throttled")
print("RootPlugin: isCaptureAlive covers every backend helper")
print("RootPlugin: restartTether re-checks the lifecycle lock")
print("VpnPlugin: UID resolver covers every tuple-preserving backend")
PY
