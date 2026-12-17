#!/usr/bin/env bash
# Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu, GPT-6.1 Sol,
# remote headless Linux. Host-only; no remount, migration, cleanup or autostart.
set -euo pipefail
umask 077
workspace=${SPOOLRIPPER_WORKSPACE:-/home/fred/co-scientist-outputs/spoolripper}
scratch=${SPOOLRIPPER_SCRATCH:-/home/fred/co-scientist-outputs/projectPurge/spoolripper}
runtime=${SPOOLRIPPER_RUNTIME:-/home/fred/co-scientist-outputs/tmspool/spoolripper}
runtime_mount=${SPOOLRIPPER_RUNTIME_MOUNT:-/home/fred/co-scientist-outputs/tmspool}
runtime_source=${SPOOLRIPPER_RUNTIME_SOURCE:-/dev/mapper/vgSDD-tmspool}
runtime_fstype=${SPOOLRIPPER_RUNTIME_FSTYPE:-ext4}
test_tmp="$runtime/.test-tmp"
package=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
guard="$package/runtime_guard.py"
rebuild=0; system_python=0; check_only=0
for arg in "$@"; do
    case "$arg" in
        --rebuild) rebuild=1 ;;
        --system-python) system_python=1 ;;
        --check-runtime) check_only=1 ;;
        --help)
            printf '%s\n' 'Usage: bash install-local.sh [--rebuild] [--system-python] [--check-runtime]' \
              '--rebuild: build/test existing checkouts; never reset source or overwrite existing config/launchers.' \
              '--system-python: use preprovisioned Python instead of installing a private renderer venv.' \
              '--check-runtime: read-only actual-mount/private-directory preflight; create nothing.' \
              'Runtime: private tmspool/spoolripper; tests: runtime/.test-tmp; never the old synchronous coSci root.'
            exit 0 ;;
        *) printf 'Unknown option: %s\n' "$arg" >&2; exit 2 ;;
    esac
done
fail() { printf 'SETUP STOPPED: %s\n' "$*" >&2; exit 1; }
command -v python3 >/dev/null || fail 'python3 missing'
[[ -f "$guard" ]] || fail 'runtime_guard.py must accompany this installer'
guard_runtime() {
    python3 "$guard" --runtime "$1" --mountpoint "$runtime_mount" \
      --source "$runtime_source" --fstype "$runtime_fstype" "${@:2}"
}
guard_runtime "$runtime"
if (( check_only )); then exit 0; fi
# Never replace client executables underneath a running older collector/adapter.
# Endpoint presence also refuses unexplained stale state; no unlink/stop occurs.
if (( rebuild )); then python3 "$package/assert_stopped.py" "$runtime"; fi
for tool in git make cc pkg-config sha256sum; do
    command -v "$tool" >/dev/null || fail "missing $tool; see deployment README.md"
done
pkg-config --exists ncurses openssl || fail 'ncurses/OpenSSL development packages missing'
python3 - "$workspace" "$scratch" "$runtime" "$test_tmp" <<'PY'
from pathlib import Path
import sys
if any(not Path(p).is_absolute() or any(c.isspace() for c in p) for p in sys.argv[1:]):
    raise SystemExit('Installation paths must be absolute and contain no whitespace (Makefile constraint)')
workspace, scratch, runtime, test_tmp = map(lambda p: Path(p).resolve(), sys.argv[1:])
roots = [workspace, scratch, runtime]
for i, root in enumerate(roots):
    for other in roots[i+1:]:
        if root == other or root in other.parents or other in root.parents:
            raise SystemExit('Source, expendable and runtime roots must be separate/non-nested')
if len(str(runtime / '.run/AAAAAAAAAAAAAAAA.sock').encode()) > 107:
    raise SystemExit('Runtime root too long for maximum-length printer IDs')
if len(str(test_tmp / 'lprip-12345678/.run/native-LP01.sock').encode()) > 107:
    raise SystemExit('Test fixture path too long for Unix control sockets')
if len(str(test_tmp / 'mn-12345678/r/.run/collector-LP01.sock').encode()) > 107:
    raise SystemExit('Managed-native test path too long for Unix control sockets')
PY
if (( rebuild )); then
    git -C "$workspace/lprip" rev-parse --git-dir >/dev/null || fail 'existing lprip checkout not found'
    git -C "$workspace/prt1403" rev-parse --git-dir >/dev/null || fail 'existing prt1403 checkout not found'
else
    [[ -f "$package/manifest.json" && -f "$package/SHA256SUMS" ]] || fail 'use the extracted delivery package'
    (cd -- "$package" && sha256sum -c SHA256SUMS) || fail 'package integrity check failed'
    for target in lprip prt1403 bin config.env docs; do
        [[ ! -e "$workspace/$target" && ! -L "$workspace/$target" ]] || fail "existing $workspace/$target will not be replaced; use the incremental update/rebuild procedure"
    done
fi
mkdir -p -- "$workspace" "$scratch/build/lprip" "$scratch/build/prt1403" "$scratch/cache"
guard_runtime "$runtime" --create
guard_runtime "$test_tmp" --create
export TMPDIR="$test_tmp" PIP_CACHE_DIR="$scratch/cache/pip" PYTHONDONTWRITEBYTECODE=1

if (( ! rebuild )); then
    for repo in lprip prt1403; do
        branch=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))[sys.argv[2]]["branch"])' "$package/manifest.json" "$repo")
        expected=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))[sys.argv[2]]["commit"])' "$package/manifest.json" "$repo")
        git clone --branch "$branch" "$package/$repo.bundle" "$workspace/$repo"
        [[ "$(git -C "$workspace/$repo" rev-parse HEAD)" == "$expected" ]] || fail "$repo revision differs from manifest"
        git -C "$workspace/$repo" config gc.auto 500
        git -C "$workspace/$repo" remote remove origin
    done
    git -C "$workspace/prt1403" remote add upstream https://github.com/Pynckels/prt1403.git
    if ! git -C "$workspace/prt1403" show-ref --verify --quiet refs/heads/main; then
        git -C "$workspace/prt1403" branch main 48665d733849eb6dfee1a8529c280c3a0875cbb4
    fi
    mkdir -m 700 -- "$workspace/bin"
    cp -R -- "$package/docs" "$workspace/docs"
    ln -s ../lprip "$workspace/docs/lprip"
    ln -s ../prt1403 "$workspace/docs/prt1403"
fi

# Preserve existing configuration. Refuse legacy roots/unguarded launchers,
# rather than silently migrating state or replacing operator edits.
if [[ -e "$workspace/config.env" || -L "$workspace/config.env" ]]; then
    python3 - "$workspace/config.env" <<'PY'
import os, stat, sys
p=sys.argv[1]; s=os.lstat(p)
if not stat.S_ISREG(s.st_mode) or s.st_uid!=os.geteuid() or s.st_mode & 0o077:
    raise SystemExit('Existing config must be an owned private regular file; no chmod/rewrite performed')
PY
    (
        source "$workspace/config.env"
        [[ "${LPRIP_ROOT:-}" == "$runtime" && "${SPOOLRIPPER_RUNTIME_MOUNT:-}" == "$runtime_mount" && \
           "${SPOOLRIPPER_RUNTIME_SOURCE:-}" == "$runtime_source" && "${SPOOLRIPPER_RUNTIME_FSTYPE:-}" == "$runtime_fstype" ]] || \
          fail 'existing config is not the approved guarded runtime layout; manual review required (no migration performed)'
    )
    grep -q '^# spoolripper guarded launcher v1$' "$workspace/bin/lprip" || fail 'existing launcher not recognized as guarded; not overwritten'
fi

python="$scratch/venv/bin/python"
if (( system_python )); then
    python=$(command -v python3)
else
    if [[ ! -x "$python" ]]; then
        python3 -m venv "$scratch/venv" || fail 'cannot create venv; install local python3-venv'
    fi
    # LOCAL-HOST installation only. Sandbox tests use managed --system-python.
    "$python" -m pip install -r "$workspace/prt1403/requirements.txt" -r "$workspace/prt1403/tests/requirements-sim990.txt"
fi
"$python" - <<'PY'
import fpdf, fontTools, PIL, pypdf
if not hasattr(fpdf.FPDF, 'polygon'):
    raise SystemExit('fpdf2 required, not legacy PyFPDF')
print('Renderer dependencies:', fpdf.__version__, fontTools.__version__, PIL.__version__, pypdf.__version__)
PY
python3 -m unittest discover -s "$workspace/lprip/deployment" -p test_runtime_guard.py -v
make -C "$workspace/lprip" test test-operator test-native test-managed test-plain test-history test-pdf-helper BUILD="$scratch/build/lprip"
make -C "$workspace/prt1403" -f Makefile.sim990 test BUILD="$scratch/build/prt1403" PYTHON="$python"

if [[ ! -e "$workspace/config.env" && ! -L "$workspace/config.env" ]]; then
    [[ -d "$workspace/bin" && ! -L "$workspace/bin" ]] || fail 'missing/unsafe launcher directory; inspect incomplete installation'
    for launcher in lprip prt1403 sim990_1403_filter; do
        [[ ! -e "$workspace/bin/$launcher" && ! -L "$workspace/bin/$launcher" ]] || fail "existing launcher $launcher will not be replaced"
    done
    {
        printf '# Host-only guarded spool configuration. No SIM990 wiring.\n'
        printf '# Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu, GPT-6.1 Sol; remote headless Linux.\n'
        printf 'LPRIP_ROOT=%q\nSPOOLRIPPER_RUNTIME_MOUNT=%q\nSPOOLRIPPER_RUNTIME_SOURCE=%q\nSPOOLRIPPER_RUNTIME_FSTYPE=%q\n' \
          "$runtime" "$runtime_mount" "$runtime_source" "$runtime_fstype"
        printf '%s\n' 'LPRIP_PRINTERS=LP01,LP02' 'LPRIP_DEFAULT_PRINTER=LP01' \
          'LPRIP_FILENAME=lp-{printer}-{date}-NNNNNN-XXXXXX' \
          'LPRIP_FILEPATH=reports/{printer}/{date}' 'LPRIP_EXTENSION=.lst' 'LPRIP_FORMAT=raw' \
          "LPRIP_DESCRIPTION='Local virtual-printer output'" \
          '# Native capture disabled until an explicit current source/start policy is chosen.' \
          '# LPRIP_LP01_NATIVE_SOURCE=/absolute/private/regular/lp01.out' \
          '# LPRIP_LP01_NATIVE_FROM=end' '# LPRIP_LP01_NATIVE_MODE=plain'

    } > "$workspace/config.env"
    {
        printf '#!/usr/bin/env bash\n# spoolripper guarded launcher v1\nset -euo pipefail\nset -a\nsource %q\nset +a\n' "$workspace/config.env"
        printf '%s\n' 'for arg in "$@"; do' \
          '  case "$arg" in --root|--root=*) echo "Use the guarded config root; wrapper --root overrides are refused" >&2; exit 2;; esac' 'done'
        printf 'python3 %q --runtime "$LPRIP_ROOT" --mountpoint "$SPOOLRIPPER_RUNTIME_MOUNT" --source "$SPOOLRIPPER_RUNTIME_SOURCE" --fstype "$SPOOLRIPPER_RUNTIME_FSTYPE" >/dev/null\n' \
          "$workspace/lprip/deployment/runtime_guard.py"
        printf 'exec %q "$@"\n' "$scratch/build/lprip/lprip"
    } > "$workspace/bin/lprip"
    {
        printf '#!/usr/bin/env bash\nset -euo pipefail\n'
        printf 'exec %q %q "$@"\n' "$python" "$workspace/prt1403/prt1403"
    } > "$workspace/bin/prt1403"
    {
        printf '#!/usr/bin/env bash\nset -euo pipefail\n'
        printf 'exec %q "$@"\n' "$scratch/build/prt1403/sim990_1403_filter"
    } > "$workspace/bin/sim990_1403_filter"
    chmod 700 "$workspace/bin/lprip" "$workspace/bin/prt1403" "$workspace/bin/sim990_1403_filter"
fi
# Add the new guarded sidecar launcher without replacing existing launchers/config.
if [[ ! -e "$workspace/bin/lpnative" && ! -L "$workspace/bin/lpnative" ]]; then
    {
        printf '#!/usr/bin/env bash\n# spoolripper guarded native launcher v1\nset -euo pipefail\nset -a\nsource %q\nset +a\n' "$workspace/config.env"
        printf '%s\n' 'for arg in "$@"; do' \
          '  case "$arg" in --root|--root=*) echo "Use the guarded config root; wrapper --root overrides are refused" >&2; exit 2;; esac' 'done'
        printf 'python3 %q --runtime "$LPRIP_ROOT" --mountpoint "$SPOOLRIPPER_RUNTIME_MOUNT" --source "$SPOOLRIPPER_RUNTIME_SOURCE" --fstype "$SPOOLRIPPER_RUNTIME_FSTYPE" >/dev/null\n' \
          "$workspace/lprip/deployment/runtime_guard.py"
        printf 'exec %q "$@"\n' "$scratch/build/lprip/lpnative"
    } > "$workspace/bin/lpnative"
    chmod 700 "$workspace/bin/lpnative"
else
    [[ ! -L "$workspace/bin/lpnative" ]] && grep -q '^# spoolripper guarded native launcher v1$' "$workspace/bin/lpnative" || fail 'existing native launcher unrecognized; not overwritten'
fi
# Add a separate launcher: never overwrite the user's runtime/cvtpdf.sh.
if [[ ! -e "$workspace/bin/cvtpdf" && ! -L "$workspace/bin/cvtpdf" ]]; then
    {
        printf '#!/usr/bin/env bash\n# spoolripper sealed PDF helper v1\nset -euo pipefail\nset -a\nsource %q\nset +a\n' "$workspace/config.env"
        printf 'python3 %q --runtime "$LPRIP_ROOT" --mountpoint "$SPOOLRIPPER_RUNTIME_MOUNT" --source "$SPOOLRIPPER_RUNTIME_SOURCE" --fstype "$SPOOLRIPPER_RUNTIME_FSTYPE" >/dev/null\n' "$workspace/lprip/deployment/runtime_guard.py"
        printf 'exec bash %q "$@"\n' "$workspace/lprip/deployment/cvtpdf.sh"
    } > "$workspace/bin/cvtpdf"
    chmod 700 "$workspace/bin/cvtpdf"
else
    [[ ! -L "$workspace/bin/cvtpdf" ]] && grep -q '^# spoolripper sealed PDF helper v1$' "$workspace/bin/cvtpdf" || fail 'existing cvtpdf launcher unrecognized; not overwritten'
fi
printf '\nREADY: checks passed. No persistent service started.\n'
printf 'Passive plain LP01 / operator-cut guide: %s/lprip/deployment/PLAIN.md\n' "$workspace"
printf 'Standalone legacy sidecar guide: %s/lprip/deployment/NATIVE.md (do not run beside managed mode)\n' "$workspace"
printf 'Source/config: %s\nBuild/download: %s\nRETAINED runtime: %s\nDisposable fixtures: %s\n' "$workspace" "$scratch" "$runtime" "$test_tmp"
printf 'Native (configure current source/start policy first): %q serve\nSeparate terminal: %q tui\n' "$workspace/bin/lpnative" "$workspace/bin/lpnative"
printf 'Old workspace/spool and all accepted LP01 files were left untouched. No data migration performed.\n'
