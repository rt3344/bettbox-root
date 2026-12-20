#!/usr/bin/env bash
# Host regression for bounded ROOT UID resolution and non-blocking teardown.
#
# Compiles the real RootUidLookup.kt against RootUidProc.kt and checks
# coalescing, bounded fail-open waits, failure backoff, cache hits and stop
# wake-ups. Also runs the pure Go callbackGate test and pins the wiring in
# lib_android.go (TryAcquire on the resolver path, hook removed before gate
# close, no semaphore weighted wait in TunHandler.close).
#
# Runs against a patched checkout (BETTBOX_SRC, work/Bettbox-*, or the CI
# build tree). No device, root or network is needed.
set -euo pipefail

REPO_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
LOOKUP_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootUidLookup.kt
PROC_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootUidProc.kt
RESOLVER_REL=android/app/src/main/kotlin/com/appshub/bettbox/plugins/RootUidResolver.kt
GATE_REL=core/callback_gate.go
ANDROID_REL=core/lib_android.go

SRC=${BETTBOX_SRC:-}
if [ -z "$SRC" ]; then
  for candidate in "$REPO_DIR"/work/Bettbox-* "$REPO_DIR"/work/*/Bettbox-*; do
    if [ -f "$candidate/$LOOKUP_REL" ]; then
      SRC=$candidate
      break
    fi
  done
fi
if [ -z "$SRC" ] || [ ! -f "$SRC/$LOOKUP_REL" ]; then
  echo "test-root-uid-lookup: patched source tree not found (run scripts/build.sh or set BETTBOX_SRC)" >&2
  exit 1
fi
for rel in "$PROC_REL" "$RESOLVER_REL" "$GATE_REL" "$ANDROID_REL"; do
  if [ ! -f "$SRC/$rel" ]; then
    echo "test-root-uid-lookup: missing $rel under $SRC" >&2
    exit 1
  fi
done

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

if command -v kotlinc >/dev/null 2>&1; then
  kotlinc -include-runtime -d "$TMP/root-uid-lookup-test.jar" \
    "$SRC/$PROC_REL" "$SRC/$LOOKUP_REL" \
    "$REPO_DIR/scripts/tests/RootUidLookupTest.kt"
  java -jar "$TMP/root-uid-lookup-test.jar"
else
  echo "test-root-uid-lookup: kotlinc not found; skipping Kotlin lookup regression" >&2
fi

if command -v go >/dev/null 2>&1; then
  mkdir -p "$TMP/gotest"
  cp "$SRC/$GATE_REL" "$TMP/gotest/callback_gate.go"
  cp "$REPO_DIR/scripts/tests/CallbackGateTest.go" "$TMP/gotest/callback_gate_test.go"
  (cd "$TMP/gotest" && GO111MODULE=off go test callback_gate.go callback_gate_test.go)
else
  echo "test-root-uid-lookup: go not found; skipping callbackGate regression" >&2
fi

python3 - "$SRC/$ANDROID_REL" "$SRC/$RESOLVER_REL" <<'PY'
import sys


def body_of(source, signature):
    start = source.find(signature)
    if start < 0:
        sys.exit(f"source: {signature} not found")
    depth = 0
    opened = False
    for index in range(start, len(source)):
        ch = source[index]
        if ch == "{":
            depth += 1
            opened = True
        elif ch == "}":
            depth -= 1
            if opened and depth == 0:
                return source[start:index + 1]
    sys.exit(f"source: unterminated body for {signature}")


android = open(sys.argv[1], encoding="utf-8").read()
resolver = open(sys.argv[2], encoding="utf-8").read()

close_body = body_of(android, "func (t *TunHandler) close() {")
if "Acquire(" in close_body:
    sys.exit("TunHandler.close must not wait on a semaphore")
hook_at = close_body.find("removeTunHook()")
gate_at = close_body.find("t.gate.close()")
if hook_at < 0 or gate_at < 0 or hook_at > gate_at:
    sys.exit("TunHandler.close must remove the hook before closing the callback gate")

protect_body = body_of(android, "func (t *TunHandler) handleProtect(")
if "protectLimit.Acquire(t.ctx, 1)" not in protect_body:
    sys.exit("handleProtect must wait on the cancelable protect semaphore")
if "gate.enter()" not in protect_body or "gate.leave()" not in protect_body:
    sys.exit("handleProtect must hold the callback gate across the JNI call")

resolve_body = body_of(android, "func (t *TunHandler) handleResolveProcessWithUid(")
if "TryAcquire(1)" not in resolve_body:
    sys.exit("resolver path must fail open with TryAcquire")
if "Acquire(context.Background()" in resolve_body or "Acquire(context.TODO()" in resolve_body:
    sys.exit("resolver path must not queue on the semaphore")
if "gate.enter()" not in resolve_body or "gate.leave()" not in resolve_body:
    sys.exit("resolver path must hold the callback gate across the JNI call")

if "RootUidLookup(" not in resolver:
    sys.exit("RootUidResolver must delegate lookups to RootUidLookup")
if "synchronized(lock)" in resolver:
    sys.exit("RootUidResolver must not serialize lookups on a lock")
print("RootUidResolver: bounded coalesced lookup with fail-open teardown")
PY
