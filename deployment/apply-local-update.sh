#!/usr/bin/env bash
# Incremental local-only Git update; no reset, clean, remount or publication.
# Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu,
# GPT-6.1 Sol, remote headless Linux.
set -euo pipefail
umask 077
workspace=${SPOOLRIPPER_WORKSPACE:-/home/fred/co-scientist-outputs/spoolripper}
package=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
base=f8c9c4f44064590582ae9d498a344bebe78d3da1
for arg in "$@"; do
    case "$arg" in --system-python) ;; *) echo 'Usage: bash apply-local-update.sh [--system-python]' >&2; exit 2;; esac
done
for tool in git python3 sha256sum; do command -v "$tool" >/dev/null; done
[[ -f "$package/manifest.json" && -f "$package/SHA256SUMS" ]] || { echo 'Use the extracted native-sidecar delivery package' >&2; exit 1; }
(cd -- "$package" && sha256sum -c SHA256SUMS)
# Read-only mount preflight BEFORE any Git update or directory creation.
bash "$package/install-local.sh" --check-runtime
repo="$workspace/lprip"
[[ "$(git -C "$repo" rev-parse --show-toplevel)" == "$(CDPATH= cd -- "$repo" && pwd -P)" ]] || { echo 'Unexpected Git project root' >&2; exit 1; }
[[ "$(git -C "$repo" branch --show-current)" == main ]] || { echo 'Expected local main branch; no branch switched' >&2; exit 1; }
[[ -z "$(git -C "$repo" status --porcelain --untracked-files=no)" ]] || { echo 'Tracked local changes present; nothing reset or overwritten' >&2; exit 1; }
head=$(git -C "$repo" rev-parse HEAD)
target=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["lprip"]["commit"])' "$package/manifest.json")
[[ "$head" == "$base" || "$head" == 99ed379ad3ce311be35c00c9727e1b53116dcabd || "$head" == "$target" ]] || { echo "Unexpected source revision $head; manual review required" >&2; exit 1; }
if [[ "$head" != "$target" ]]; then
    git -C "$repo" bundle verify "$package/lprip.bundle"
    ref=refs/spoolripper-delivery/native-sidecar-20261215
    git -C "$repo" fetch --no-tags "$package/lprip.bundle" "refs/heads/main:$ref"
    [[ "$(git -C "$repo" rev-parse "$ref")" == "$target" ]]
    git -C "$repo" merge --ff-only "$ref"
fi
# Use the updated tracked helper, never the old coSci TMPDIR bootstrap.
bash "$repo/deployment/install-local.sh" --rebuild "$@"
printf '\nLocal update complete; source retained in its original checkout.\n'
printf 'Updated guide: %s/deployment/README.md\n' "$repo"
