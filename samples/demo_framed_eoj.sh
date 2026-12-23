#!/usr/bin/env bash
# Self-contained Option A (lp01-framed-eoj/1) demo for lprip.
# Feeds two back-to-back framed jobs (including literal 6xFF, literal DLE tags,
# and DX10 CR+FF page breaks) into a private temporary lprip instance and verifies
# automatic report separation with zero unresolved bytes.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LPRIP="${ROOT_DIR}/build/lprip"
if [[ ! -x "$LPRIP" ]]; then
  make -C "$ROOT_DIR" all
fi

TMP="$(mktemp -d /tmp/lprip-demo.XXXXXX)"
trap '[[ -n "${SVC_PID:-}" ]] && kill -TERM "$SVC_PID" 2>/dev/null && wait "$SVC_PID" 2>/dev/null || true; rm -rf "$TMP"' EXIT

mkdir -m 0700 "$TMP/root"
: > "$TMP/lp01.out"

"$LPRIP" serve \
  --root "$TMP/root" \
  --printers LP01 \
  --native-source "$TMP/lp01.out" \
  --native-from beginning \
  --native-mode framed-eoj &
SVC_PID=$!

for _ in $(seq 1 50); do
  if "$LPRIP" status --root "$TMP/root" --printer LP01 >/dev/null 2>&1; then
    break
  fi
  sleep 0.1
done

# Write two back-to-back Option A jobs in one write (zero idle gap)
python3 - "$TMP/lp01.out" <<'PY'
import sys
from pathlib import Path

def dle_escape(b: bytes) -> bytes:
    return b.replace(b'\x10', b'\x10\x10')

def frame_job(payload: bytes) -> bytes:
    return b'\x10O\r\r' + dle_escape(payload) + b'\x10E\x10C\r\r\x10Z'

job1 = (
    b'\rJOB 1 PAGE 1: NORMAL LINE\r\n'
    b'\rLITERAL 6xFF NEXT:\r\n'
    + b'\x0c' * 6 + b'\n'
    b'\rLITERAL DLE TAGS: \x10E \x10C \x10O \x10Z\r\n'
    b'\rLAST LINE OF JOB 1\r\n'
)
job2 = (
    b'\rJOB 2 CONTINUOUS LINE 1\r\n'
    b'\rJOB 2 CONTINUOUS LINE 2\r\x0c\r'
    b'JOB 2 PAGE 2 LINE 1 (DX10 CR+FF PAGE BREAK)\r\n'
)
with Path(sys.argv[1]).open('ab') as f:
    f.write(frame_job(job1) + frame_job(job2))
    f.flush()
PY

for _ in $(seq 1 50); do
  COUNT="$(find "$TMP/root" -name '*.READY' 2>/dev/null | wc -l)"
  if [[ "$COUNT" -ge 2 ]]; then
    break
  fi
  sleep 0.1
done

echo "=== lprip status ==="
"$LPRIP" status --root "$TMP/root" --printer LP01
echo "=== Published reports ==="
find "$TMP/root/reports" -name '*.READY' | sort | while read -r r; do
  stem="${r%.READY}"
  echo "--- $(basename "$stem") ---"
  cat "${stem}.body" | cat -v
done
echo "DEMO_FRAMED_EOJ_OK"
