#!/usr/bin/env bash
# Local deployment helper for Frederico Carlos Wilhelms.
# Assistance: Academia Co-scientist / Academia.edu, GPT-6.1 Sol,
# remote headless Linux. This does not configure or start SIM990.
set -euo pipefail
umask 077

workspace=${SPOOLRIPPER_WORKSPACE:-/home/fred/co-scientist-outputs/spoolripper}
scratch=${SPOOLRIPPER_SCRATCH:-/home/fred/co-scientist-outputs/projectPurge/spoolripper}
package=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
rebuild=0
system_python=0
for arg in "$@"; do
    case "$arg" in
        --rebuild) rebuild=1 ;;
        --system-python) system_python=1 ;;
        --help)
            printf '%s\n' 'Usage: bash install-local.sh [--rebuild] [--system-python]' \
              'Default: restore both Git bundles, create a private renderer venv, build/test; do not start services.' \
              '--rebuild: rebuild existing working trees in place; no reset, clone, config overwrite or cleanup.' \
              '--system-python: use already provisioned python3 instead of creating/installing a venv.' \
              'Override paths with SPOOLRIPPER_WORKSPACE and SPOOLRIPPER_SCRATCH.'
            exit 0 ;;
        *) printf 'Unknown option: %s\n' "$arg" >&2; exit 2 ;;
    esac
done
fail() { printf 'SETUP STOPPED: %s\n' "$*" >&2; exit 1; }
for tool in git make cc python3 pkg-config; do
    command -v "$tool" >/dev/null || fail "missing $tool; see README.md for local Debian prerequisites"
done
pkg-config --exists ncurses openssl || fail 'ncurses/OpenSSL development packages missing; see README.md'
[[ "$workspace" == /* && "$scratch" == /* ]] || fail 'workspace and scratch paths must be absolute'
[[ "$workspace" != *$'\n'* && "$scratch" != *$'\n'* ]] || fail 'newline in path'
python3 - "$workspace" "$scratch" <<'PY'
from pathlib import Path
import sys
workspace, scratch = map(lambda p: Path(p).resolve(), sys.argv[1:])
if workspace == scratch or workspace in scratch.parents or scratch in workspace.parents:
    raise SystemExit('Workspace and expendable tree must be separate, non-nested directories')
if len(str(workspace / 'spool/.run/LP01.sock').encode()) > 107:
    raise SystemExit('Workspace path is too long for the private Unix control sockets')
# The test harness also creates private sockets below TMPDIR.
if len(str(scratch / 'tmp/lprip-12345678/.run/LP01.sock').encode()) > 107:
    raise SystemExit('Expendable path is too long for test-harness Unix sockets')
PY

if (( rebuild )); then
    git -C "$workspace/lprip" rev-parse --git-dir >/dev/null || fail 'existing lprip checkout not found'
    git -C "$workspace/prt1403" rev-parse --git-dir >/dev/null || fail 'existing prt1403 checkout not found'
else
    [[ -f "$package/manifest.json" && -f "$package/SHA256SUMS" ]] || fail 'run the installer from the extracted deployment package'
    (cd -- "$package" && sha256sum -c SHA256SUMS) || fail 'package integrity check failed'
    for target in lprip prt1403 bin config.env spool docs; do
        [[ ! -e "$workspace/$target" && ! -L "$workspace/$target" ]] || fail "existing $workspace/$target; nothing will be replaced (use --rebuild for an existing installation)"
    done
fi
mkdir -p -- "$workspace" "$scratch/build/lprip" "$scratch/build/prt1403" "$scratch/tmp" "$scratch/cache"
export TMPDIR="$scratch/tmp" PIP_CACHE_DIR="$scratch/cache/pip" PYTHONDONTWRITEBYTECODE=1

if (( ! rebuild )); then
    # No network clone/fetch/push. Bundles retain the actual source histories.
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
    mkdir -m 700 -- "$workspace/spool" "$workspace/bin"
    cp -R -- "$package/docs" "$workspace/docs"
    # Preserve historical source links without duplicating either project.
    ln -s ../lprip "$workspace/docs/lprip"
    ln -s ../prt1403 "$workspace/docs/prt1403"
fi

python=python3
if (( ! system_python )); then
    if [[ ! -x "$scratch/venv/bin/python" ]]; then
        python3 -m venv "$scratch/venv" || fail 'cannot create renderer venv; install python3-venv locally'
    fi
    python="$scratch/venv/bin/python"
    # This is a LOCAL-HOST installer. Co-scientist sandbox validation uses
    # --system-python with dependencies already installed through cos-install.
    "$python" -m pip install -r "$workspace/prt1403/requirements.txt" -r "$workspace/prt1403/tests/requirements-sim990.txt"
else
    python=$(command -v python3)
fi
"$python" - <<'PY'
import fpdf, fontTools, PIL, pypdf
if not hasattr(fpdf.FPDF, 'polygon'):
    raise SystemExit('fpdf2 is required, not legacy PyFPDF')
print('Renderer dependencies:', fpdf.__version__, fontTools.__version__, PIL.__version__, pypdf.__version__)
PY

make -C "$workspace/lprip" test test-operator BUILD="$scratch/build/lprip"
make -C "$workspace/prt1403" -f Makefile.sim990 test BUILD="$scratch/build/prt1403" PYTHON="$python"

# Complete missing initial configuration after a failed first setup, but never
# overwrite an existing configuration or its launchers on rebuild.
if [[ ! -e "$workspace/config.env" && ! -L "$workspace/config.env" ]]; then
    [[ -d "$workspace/bin" ]] || fail 'missing launcher directory; inspect the incomplete installation'
    for launcher in lprip prt1403 sim990_1403_filter; do
        [[ ! -e "$workspace/bin/$launcher" && ! -L "$workspace/bin/$launcher" ]] || fail "existing launcher $launcher will not be replaced"
    done
    {
        printf '# Private host spool configuration; no simulator wiring.\n'
        printf '# Direction: Frederico Carlos Wilhelms. Assistance: Academia Co-scientist / Academia.edu, GPT-6.1 Sol; remote headless Linux.\n'
        printf 'LPRIP_ROOT=%q\n' "$workspace/spool"
        printf '%s\n' 'LPRIP_PRINTERS=LP01,LP02' 'LPRIP_DEFAULT_PRINTER=LP01' \
          'LPRIP_FILENAME=lp-{printer}-{date}-NNNNNN-XXXXXX' \
          'LPRIP_FILEPATH=reports/{printer}/{date}' 'LPRIP_EXTENSION=.lst' 'LPRIP_FORMAT=raw' \
          "LPRIP_DESCRIPTION='Local virtual-printer output'"
    } > "$workspace/config.env"
    {
        printf '#!/usr/bin/env bash\nset -euo pipefail\nset -a\nsource %q\nset +a\n' "$workspace/config.env"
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
printf '\nREADY: both source checkouts built and checks passed. No persistent service was started.\n'
printf 'Persistent workspace: %s\nExpendable work: %s\n' "$workspace" "$scratch"
printf 'Start collector: %q serve\nIn another terminal: %q tui\n' "$workspace/bin/lprip" "$workspace/bin/lprip"
printf 'Keep the same Python mode on rebuild; local edits, configuration and spool evidence are not reset.\n'
