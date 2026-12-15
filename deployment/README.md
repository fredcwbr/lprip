# Local spoolripper deployment

**Frederico Carlos Wilhelms · December 15, 2026**

This package installs the **host-only prototype**: the C spooler with operator
controls and the optional prt1403 adapter/renderer contribution. It does not wire
a FIFO into SIM990, change accepted printer files, start a permanent service,
install a system daemon, contact the upstream author or submit a PR.

## Your selected directories

- Persistent workspace: `/home/fred/co-scientist-outputs/spoolripper`
- Download/build/expendable work: `/home/fred/co-scientist-outputs/projectPurge/spoolripper`

Sources, Git history, configuration, reports, journals and abort evidence stay in
the persistent workspace. Compiled binaries, Python venv/cache, test fixtures and
extracted delivery files go in the expendable tree. No automatic purge is included.
Do not purge that tree while its binaries/venv are in use; rebuild afterwards.

## 1. Local Debian prerequisites

Run these on **your local Debian workstation**, only if needed:

```sh
sudo apt update
sudo apt install git build-essential pkg-config libncurses-dev libssl-dev python3 python3-venv unzip
```

The ZIP contains source and full Git bundles, not precompiled host binaries or
Debian packages. First setup creates a private renderer venv and downloads the
Python requirements from the configured Python package index. It is source-complete,
not a dependency-offline installer. It does not use sudo itself or alter system
Python. `--system-python` is available only when you already provisioned fpdf2,
fonttools, Pillow and pypdf; use the same mode on subsequent rebuilds.

## 2. Download and extract

Download `spoolripper-local-20261215.zip` into the expendable directory. The external
`.zip.sha256` file is optional for checking the download; the ZIP also includes
an internal SHA256SUMS, which the installer checks before restoring sources.

```sh
mkdir -p /home/fred/co-scientist-outputs/projectPurge/spoolripper
cd /home/fred/co-scientist-outputs/projectPurge/spoolripper
unzip -n spoolripper-local-20261215.zip
bash spoolripper-package/install-local.sh
```

If you downloaded the optional external checksum, check it **before** extraction:

```sh
sha256sum -c spoolripper-local-20261215.zip.sha256
```

`unzip -n` does not replace existing extraction files. Use a fresh extraction
location for a later delivery; do not mix versions. The installer checks the
internal checksums, restores each original Git project locally from its bundle,
verifies its commit, builds both projects and runs their checks. It does not
network-clone or fetch source. Existing target checkouts/configuration/spool
folders are refused rather than replaced. If setup fails after sources were
restored, correct the prerequisite and use the rebuild command below.

## 3. Installed layout

```text
/home/fred/co-scientist-outputs/spoolripper/
  lprip/             canonical local C project, under Git
  prt1403/           canonical local upstream-contribution checkout, under Git
  config.env         host spool configuration
  bin/               convenience launchers (not a global installation)
  spool/             PRIVATE, RETAINED reports/journals/abort actions
  docs/              supplied design, papers and handoff records

/home/fred/co-scientist-outputs/projectPurge/spoolripper/
  spoolripper-local-20261215.zip
  spoolripper-package/    extracted delivery, including Git bundles
  build/                 compiled binaries
  venv/                  isolated PDF-renderer dependencies
  cache/                 Python download cache
  tmp/                   isolated build/test temporary files
```

Local configuration defaults to LP01/LP02 with the explicit v1 wire profile,
raw requested output, and reports below `spool/reports/`. The service root is
short enough for Unix-domain sockets at the selected path. Retained spool data
is deliberately **not** under projectPurge.

The docs folder contains relative links to the two canonical source checkouts,
not duplicate project trees, so the handoff records' source links still work.

The local lprip checkout has no publishing remote. The prt1403 checkout has an
`upstream` reference to Pynckels/prt1403, but no personal publishing fork remote.
History and the original pinned renderer base remain available for comparison.
The draft commit identities are retained; review your real author identity and
any maintainer requirements before a later public contribution.

## 4. Start manually

In terminal A:

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lprip serve
```

In terminal B:

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lprip tui
```

The collector stays in the foreground. Ctrl-C in **that host collector terminal**
requests orderly shutdown. This is not the SIM990 monitor escape command.
Quitting the ncurses UI does not stop the collector.

Synthetic demonstration only, from another host terminal:

```sh
printf ' First local report\n\013Second page\n\014\014\014\014\014\014\n' > \
  /home/fred/co-scientist-outputs/spoolripper/spool/.run/LP01.fifo
/home/fred/co-scientist-outputs/spoolripper/bin/lprip list --printer LP01
/home/fred/co-scientist-outputs/spoolripper/bin/lprip inquire --printer LP01
```

Do not send arbitrary existing native output through that FIFO and assume it is
already in the selected v1 framing. No native adapter/emitter was installed.

Operator controls remain host-side:

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lprip ABORT CLOSE --printer LP01 'operator will regenerate output manually'
/home/fred/co-scientist-outputs/spoolripper/bin/lprip resume --printer LP01
```

ABORT CLOSE retains raw evidence and leaves the LP HELD. Establish quiet input
and the next valid record boundary before RESUME. FINISH/COMPLETE are complete-record
snapshot aliases, not application-success acknowledgments. See the supplied
operator-control record for details.

## 5. Render a sealed capture manually

The adapter and renderer are built/tested but are not automatically invoked by
the spooler. After the synthetic report above:

```sh
workspace=/home/fred/co-scientist-outputs/spoolripper
scratch=/home/fred/co-scientist-outputs/projectPurge/spoolripper
wire=$(find "$workspace/spool/reports/LP01" -type f -name '*.wire' -print -quit)
view=$(mktemp "$scratch/report-view-XXXXXXXX")
mkdir -p "$workspace/spool/rendered"
"$workspace/bin/sim990_1403_filter" < "$wire" > "$view" &&
  "$workspace/bin/prt1403" -e --report-trailers -i "$(basename "$wire")" \
  -o "$workspace/spool/rendered/local-demo.pdf" "$view"
```

The renderer refuses an existing PDF unless explicitly told otherwise; do not
add overwrite flags blindly. The adapter's printable-ASCII view is lossy and
never substitutes for the exact `.wire` capture. No guest completion status or
automatic guest reprint is involved.

## 6. Rebuild after purging expendable binaries/dependencies

Stop running host collectors before replacing binaries. Then:

```sh
bash /home/fred/co-scientist-outputs/spoolripper/lprip/deployment/install-local.sh --rebuild
```

This rebuilds the existing working trees and recreates the expendable venv if
needed. It does not reclone/reset source, overwrite existing configuration or
launchers, remove spool evidence, or delete local edits. Missing initial
configuration can be completed after an interrupted first setup. Do not change
workspace/scratch paths or Python mode casually after installation; launchers
refer to the initially selected paths.

## Verification and limits

Setup runs 30 parser cases, four separation checks and four direct live-operator
checks for lprip, plus 13 adapter and 10 renderer-suite methods for prt1403. The
renderer suite includes actual PDFs and ten legacy configurations. Test services
are temporary and shut down; no persistent service is started. Collision/crash
recovery remain harness assumptions: no crash injection, restart-tail fixture or
automatic-reconciliation acceptance test is added by this deployment.

Host deployment still requires local acceptance. Cloud extraction/build checks
are not evidence that your workstation, guest or hardware has already run it.
The bundle manifest identifies exact source commits; runtime behavior remains
lprip 0.2.0-operator and the existing local prt1403 contribution candidate.

## Attribution and licensing

Direction: **Frederico Carlos Wilhelms**. Assistance: **Academia Co-scientist /
Academia.edu**, **GPT-6.1 Sol**, **remote headless Linux**. TI, **Dave Pitts**,
**Filip Pynckels**, **Matthew R. Wilson**, **Ralph Benzinger**, original contributors
and historical-source credits remain in the respective projects/documents.
Upstream GPL/font notices are retained in the Git bundle/checkout. No blanket
relicensing of the separate lprip project or publishing authorization is implied.
