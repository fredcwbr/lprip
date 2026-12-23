# Guarded local spoolripper deployment

> **Authoritative Status (2026-12-23 — Option A `lp01-framed-eoj/1` Supported; `plain` Remains Default):**
> This notice supersedes the historical "driver work stays deferred" remarks below:
> - **`--native-mode plain` (default):** Preserved unchanged for unmodified/disabled (`ENABLE=0`) DX10 guests and operator-driven cuts (`PLAIN.md`).
> - **`--native-mode framed-eoj` (opt-in Option A, `lp01-framed-eoj/1`):** Required when pairing with the promoted `SYS300` guest (`77805ca4...`, where `D300C` + `OQ$COPY` Option A hooks are enabled). Run `make test-framed-eoj` to verify.
> - **Primary startup boundary:** Promoting `host-reference-pristine-SYS300/system.dsk` does **not** automatically alter `LP01-start-pristine.sh` or existing `plain` host launch scripts; updating primary startup to pass `--native-mode framed-eoj` is an explicit operator step.
> - **Completion caveats preserved:** A sealed `lp01-framed-eoj/1` report (`application_exit: null`) proves transport-envelope completion (`EOJ + CLOSE`), not guest application exit status or physical printer drain. Historical SCI F1 / foreground-return caveats remain separate.
> - **Standalone rendering (`cvtpdf.sh`):** Expects `$TOOLS/sim990_1403_filter` (buildable from `contrib/sim990_1403_filter/sim990_1403_filter.c`) and `$TOOLS/prt1403` (<https://github.com/Pynckels/prt1403>); see `MANUAL.md §6`. For standalone rebuilds without historical ZIP archives, use `install-local.sh --rebuild` or `make BUILD=...`.

---

**Passive checkpoint version0.4 (historical):** use [PLAIN.md](PLAIN.md). Standard LP01 is passively framed in column1; native serve/tui aliases provide operator-only cuts without mandatory QUIET. Interim loss is accepted; consistency/driver work waits for catalog recovery and Y2K. Rebuild includes `test-plain`; the sealed PDF helper selects the consumer protocol from the manifest. Earlier normalized/strict-handover instructions below are retained for their explicit legacy mode.

**December16 managed correction:** [MANAGED.md](MANAGED.md) is the current guide. `serve` can own an explicitly configured native LP01 backend; both clients and ncurses use its byte-fenced dispositions. Installer rebuilds now refuse existing control endpoints or held host locks instead of replacing executables underneath the running Dec15 prototype. The absent `bin/cvtpdf` launcher is added without replacing the user's runtime `cvtpdf.sh`, config or other launchers. Older ZIPs below remain historical and unchanged. Driver work stays deferred; no simulator/recovery restart is authorized by the update.

**Native sidecar addition:** for the latest package `spoolripper-native-sidecar-20261215.zip`, read [NATIVE.md](NATIVE.md). Its updater supports the accepted 99ed379 installation, adds a guarded `lpnative` launcher without replacing configuration, and runs `test-native` in addition to the checks below. The filesystem correction remains unchanged; the earlier fsfix package/instructions below are historical. Live native-source connection still requires your exact regular-file path and starting boundary.

**Frederico Carlos Wilhelms · December 15, 2026**

This supersedes the original bootstrap's filesystem layout, not the C wire
protocol or operator semantics. The original installer placed test/runtime I/O
on synchronous coSci. On alpha, the unchanged binary passed parser30 + separation4
+ operator4 in 0.466 s when only test TMPDIR moved to tmpfs. Do not rerun the old
installer: use this correction.

## Approved layout

| Purpose | Path |
|---|---|
| Source, Git history, configuration, launchers | `/home/fred/co-scientist-outputs/spoolripper` |
| Downloads, compiled binaries, renderer venv/cache | `/home/fred/co-scientist-outputs/projectPurge/spoolripper` |
| **Retained runtime** | `/home/fred/co-scientist-outputs/tmspool/spoolripper` |
| Disposable private test fixtures | `/home/fred/co-scientist-outputs/tmspool/spoolripper/.test-tmp` |

The runtime subdirectory was explicitly approved at 13:46 UTC. It is separate
from all existing LP01 files. No mount/remount, old-root cleanup, data migration,
SIM990 configuration change, system service or upstream publication is included.
The old `workspace/spool` and `projectPurge/.../tmp` directories are left alone.

## Existing installation: apply the incremental correction

Download `spoolripper-local-fsfix-20261215.zip` into your existing download folder:

```sh
cd /home/fred/co-scientist-outputs/projectPurge/spoolripper
unzip -n spoolripper-local-fsfix-20261215.zip
bash spoolripper-fsfix/apply-local-update.sh
```

Use a fresh extraction directory if that exact fsfix extraction already exists.
Optional external download check, before extracting:

```sh
sha256sum -c spoolripper-local-fsfix-20261215.zip.sha256
```

The updater checks internal checksums and performs a **read-only runtime mount
preflight before updating Git**. It fast-forwards the existing lprip `main` from
`f8c9c4f44064590582ae9d498a344bebe78d3da1` using the local Git bundle, then runs
the new tracked installer with `--rebuild`. No reset, clean, reclone, branch
switch or force update is used. Tracked local edits/unexpected revisions are
refused; unrelated untracked files are preserved (Git also refuses conflicting
untracked paths). prt1403 is not updated. No source is fetched from the network.
If tests fail, the source fast-forward remains recorded; there is no automatic
rollback or disposal of evidence. Rebuild after correcting the reported issue.

For the reported failed initial setup, config/launchers do not yet exist; they
are created after checks pass. Existing configuration and launchers are never
overwritten. Legacy roots or unrecognized/unguarded launchers require manual
review; no attempt is made to migrate a possibly live spool.

Stop any operational collectors before rebuilding. Temporary test services are
started and stopped by the tests; the operational collector is **not** autostarted.

## What the guard checks

`runtime_guard.py` opens the actual existing target/parent directory, obtains its
kernel `mnt_id` through `/proc/self/fdinfo`, and reads that mount's entry from
`/proc/self/mountinfo`. It requires:

- Actual mountpoint `/home/fred/co-scientist-outputs/tmspool`.
- Source `/dev/mapper/vgSDD-tmspool` (equivalent block-device aliases allowed).
- ext4, writable, and no `sync` or `dirsync` in either mount-option layer.
- A private runtime **below**, not equal to, the mount root.
- Existing runtime/test directories owned by the invoking user with mode 0700;
  symlink targets are refused and permissions are not silently changed.

A missing expected mount/parent is not recreated. Only the approved runtime and
its private `.test-tmp` child may be created. The guard is repeated on directory
creation and by the generated lprip launcher before every invocation. The
launcher refuses command-line `--root` overrides; configure the intended root
explicitly instead. Directly running the bare C binary does not add this guard.
These are preflight/launch checks, not atomic protection against an administrator
changing mounts concurrently, a durability certification or crash recovery.

Read-only check, creating nothing:

```sh
bash /home/fred/co-scientist-outputs/spoolripper/lprip/deployment/install-local.sh --check-runtime
```

## Checks and dependencies

Setup runs 14 deployment-policy/private-directory checks; lprip's unchanged
30 parser + four separation + four live-operator checks; and prt1403's 13 adapter
+ 10 renderer-suite methods. The latter generate real PDFs and compare ten legacy
configurations. No collision/crash/restart-tail/reconciliation test is introduced.
The runtime C code remains `0.2.0-operator`; no timeout increase is made.

The ZIP contains full source/Git histories, not Debian packages or host binaries.
Local Debian prerequisites, if missing:

```sh
sudo apt update
sudo apt install git build-essential pkg-config libncurses-dev libssl-dev python3 python3-venv unzip
```

The default rebuild reuses/recreates the private renderer venv and installs the
project requirements into it as needed. Source-complete does not mean dependency-
offline. `--system-python` is only for an already provisioned Python environment;
use the same Python mode consistently. Sandbox verification uses managed packages
with this option; local venv/network installation remains a local acceptance step.

## Start manually after READY

Terminal A:

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lprip serve
```

Terminal B:

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lprip tui
```

The collector remains in the foreground. Ctrl-C in that **host collector terminal**
requests orderly shutdown; this is not the SIM990 monitor escape. Quitting the
ncurses UI does not stop the collector.

Synthetic producer example only (selected v1 framing, not native SIM990 output):

```sh
printf ' First local report\n\013Second page\n\014\014\014\014\014\014\n' > \
  /home/fred/co-scientist-outputs/tmspool/spoolripper/.run/LP01.fifo
/home/fred/co-scientist-outputs/spoolripper/bin/lprip list --printer LP01
```

Retain the entire runtime: `.spool` journals/actions, reports, checkpoints and
control state. Only `.test-tmp` holds disposable test fixtures. Never put retained
jobs in `/tmp` or projectPurge. No automatic cleanup is installed.

PDF rendering remains explicitly requested, not automatically triggered:

```sh
workspace=/home/fred/co-scientist-outputs/spoolripper
scratch=/home/fred/co-scientist-outputs/projectPurge/spoolripper
runtime=/home/fred/co-scientist-outputs/tmspool/spoolripper
wire=$(find "$runtime/reports/LP01" -type f -name '*.wire' -print -quit)
view=$(mktemp "$scratch/report-view-XXXXXXXX")
mkdir -p "$runtime/rendered"
"$workspace/bin/sim990_1403_filter" < "$wire" > "$view" &&
  "$workspace/bin/prt1403" -e --report-trailers -i "$(basename "$wire")" \
  -o "$runtime/rendered/local-demo.pdf" "$view"
```

Existing PDF output is refused, not overwritten. The derived ASCII view is lossy;
retain the exact wire. ABORT CLOSE/HOLD/RESUME and manual guest regeneration retain
their existing semantics; host disposition never changes guest job status.

## Future rebuild / genuinely fresh installation

After source is updated, rebuild in place with:

```sh
bash /home/fred/co-scientist-outputs/spoolripper/lprip/deployment/install-local.sh --rebuild
```

For a genuinely fresh workstation with no target checkouts/config/launchers,
`bash spoolripper-fsfix/install-local.sh` restores both bundled source histories.
Do not use fresh-install mode over the current partial installation.

Cloud validation may override SPOOLRIPPER_WORKSPACE, SPOOLRIPPER_SCRATCH,
SPOOLRIPPER_RUNTIME, SPOOLRIPPER_RUNTIME_MOUNT, SPOOLRIPPER_RUNTIME_SOURCE and
SPOOLRIPPER_RUNTIME_FSTYPE to match an isolated sandbox mount. These do not bypass
policy checks; production defaults are the approved alpha layout above.

## Attribution

Direction: **Frederico Carlos Wilhelms**. Assistance: **Academia Co-scientist /
Academia.edu**, **GPT-6.1 Sol**, **remote headless Linux**. TI, **Dave Pitts**,
**Filip Pynckels**, **Matthew R. Wilson**, **Ralph Benzinger** and historical-source
credits/notices remain. Upstream GPL/font notices are retained. No blanket
relicensing, author contact, PR acceptance or publication permission is implied.
