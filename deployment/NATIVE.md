# Single-printer read-only native-file sidecar — legacy standalone mode

**December16 update:** use [MANAGED.md](MANAGED.md) for the current serve-managed backend and coordinated CLI/ncurses controls. This file preserves the standalone prototype's interfaces/constraints. The Dec15 source-not-yet-live wording below is historical: project reports16/17 record its successful live alpha demonstration. That does not establish alpha deployment of the new managed revision. Never run a standalone follower beside a managed native channel.

**Frederico Carlos Wilhelms · December 15, 2026**

`lpnative` follows the **existing regular printer file**, opened read-only. It does
not change SIM990's `a p` attachment, CRU/IRQ configuration, guest LPDSR, guest
media, source permissions or file contents. This is a single-source **LP01**
bridge, not a multiple-native-printer implementation. A live alpha/SIM990 trial
has not yet been performed; the exact active source filename must be supplied.

```text
unchanged SIM990 PR → existing append-only regular file
                               ↓ read-only pread
                 lpnative → native.bin + v1-intent.bin + events.jsonl
                               ↓ normalized v1 records
                         LP01.fifo → lprip
                               ↑
          lpnative finish --quiet → byte fence → operator RIP
```

## Update the existing installation

Download `spoolripper-native-sidecar-20261215.zip` to your established download
folder. If the new host lprip collector is running, stop it orderly in its own
terminal before rebuilding. **Do not stop/change SIM990 or the accepted printer
attachment for this installation step.** Do not delete retained work.

```sh
cd /home/fred/co-scientist-outputs/projectPurge/spoolripper
unzip -n spoolripper-native-sidecar-20261215.zip
bash spoolripper-native-sidecar/apply-local-update.sh
```

The updater accepts the previous `99ed379` installation (or the earlier `f8c9c4f`),
checks package/mount policy, and fast-forwards the same clean Git checkout using
the bundled source. No reset/reclone/branch switch, remount, data migration,
source-file attachment or service autostart occurs. Existing config and launchers
are preserved; a missing guarded `bin/lpnative` launcher is added. prt1403 source
is unchanged. Unrecognized existing launchers or tracked local edits are refused.
The old delivery ZIPs remain unchanged.

No additional Python dependencies are introduced. Native translation/following
and control are C; Python is only used for deployment guarding and test driving.
Interactive monitoring remains the existing ncurses UI, not a new text prompt.

## Before connecting a live source

1. Identify the exact **current regular output file** attached to SIM990; do not
   guess from old session names or attach a new file. The sidecar requires an
   absolute, non-symlink final pathname and refuses a source inside its own
   runtime tree. Supply the actual path before a live trial.
2. The producer must keep that same inode append-only for this session. Do not
   restart/reattach/truncate/rotate it underneath the sidecar.
3. Start lprip normally. LP01 must be READY, not HELD/FAULT, have no unclosed wire
   or partial record, and have no other FIFO producer. LP02 is not used by this
   sidecar. Do not send synthetic data to LP01 once this bridge owns it.
4. Choose **explicitly** whether to import the existing file from byte zero or
   start with future output at a known boundary. No implicit replay/resume occurs.

The source open attempts `O_NOATIME`; when permissions disallow it, the fallback
is still read-only but may update access time. `source_noatime` reports the actual
mode. No source lock is taken, so the simulator is never made to wait for a
sidecar-owned source-file lock. The usual shared-disk/storage constraints remain.

## Start a session for new output

Terminal A, collector (if not already running):

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lprip serve
```

Before printing the next guest report, ensure the source is quiet at the intended
starting boundary. Terminal B, replace the placeholder with the **actual** file:

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lpnative run \
  --source '/ABSOLUTE/PATH/TO/CURRENT/PRINTER-FILE' --from end --quiet
```

`--from end` snapshots the current size and intentionally skips earlier bytes;
`--quiet` is your assertion of a suitable source boundary, not an OS/guest fence.
For an explicitly chosen import of an existing complete capture instead, use
`--from beginning` without `--quiet`. The same append-only/identity requirements
apply. Importing an old file does not identify its historical job boundaries.
The follower stays in the foreground. Never point SIM990 directly at LP01.fifo.

Terminal C, noninteractive status (or use the ncurses UI for collector inquiry):

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lpnative status
```

A FAULT response deliberately gives a nonzero CLI exit status but remains JSON;
the sidecar stays inquiry-capable and stops reading/transmitting new source data.

## Operator-controlled report snapshots

After the intended guest output is complete and flushed to its regular file,
quiesce the producer at the intended boundary and wait for the sidecar to catch up.
Then:

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lpnative finish --quiet
# Optional requested output name and relative directory:
/home/fred/co-scientist-outputs/spoolripper/bin/lpnative finish --quiet \
  'listing-NNNNNN.rpt' 'reports/LP01/manual'
```

The two examples are alternatives for a report, not commands to run twice blindly.
The sidecar first requires current visible size == captured offset, explicitly
flushes a pending partial line/page into a derived record, and checks visible size
again. It waits until lprip has captured exactly its expected absolute v1 byte
count at a complete-record boundary, with the expected previous closed offset.
Only then does it request ordinary **operator_snapshot RIP**, log the returned
receipt and advance its source-range checkpoint. New data appended after the
chosen source fence belongs to later capture; this is not a guest EOJ fence.
An empty repeat returns NO_DATA. A busy/uncaught-up source is not sealed.

**While this sidecar owns LP01, do not use the collector TUI's RIP/FINISH/ABORT/
RESUME controls for LP01 directly. Use `lpnative finish --quiet`.** Status/history/
inquiry are fine. Unexpected collector closure, non-ready state or extra bytes
are faulted when observed; the sidecar cannot prevent another same-user writer
or manual control action racing its checks. One cooperative producer/operator
owns the channel. It is not a transactional/exclusive-writer guarantee.

`--quiet` cannot prove the guest flushed stdio, completed its application or will
not append again. A FIFO write is not durable publication. Silence/EOF never ends
a report, ordinary FF never ends a report, and no guest job status is changed.

## Retained evidence and transformation

Each run creates a unique private directory:

```text
/home/fred/co-scientist-outputs/tmspool/spoolripper/.native/LP01/<session>/
  native.bin       exact observed native bytes, starting at native_capture_start
  v1-intent.bin    derived records intended for FIFO transmission
  events.jsonl     host UID/time, identity, source offsets, prefix hash and receipts
```

Native chunks are archived and synced before derived records for that chunk are
sent. Wire intent is separately logged/synced before FIFO writes. Counts distinguish
intended bytes from bytes accepted by the FIFO; neither means publication until
the collector receipt confirms it. On storage/sync errors, retention may be only
a partial prefix; the sidecar faults, does not claim completeness and never
modifies the source to repair it. No automatic delivery retry/replay is performed.

The **native_prefix_sha256** is cumulative over this session's native.bin prefix,
not an individual report hash. Each PUBLISHED event maps `[report_source_start,
native_captured_through)` to the collector receipt; subtract native_capture_start
to index that source interval inside native.bin. lprip's report `.wire`/hashes
refer to the **augmented v1 stream**, not the original guest/native bytes.

The explicit byte profile is ASCII-compatible CR/LF/FF:

- Native LF ends a line; an extra v1 carriage-control byte protects payload from
  being mistaken for control. Existing leading spaces and literal `RIP` survive.
- CR immediately before LF or FF is folded out of the derived view. Other CRs
  remain payload; overprinting is not emulated.
- FF becomes ordinary pagination (VT control in v1). A page eject inside a line,
  repeated page ejects or an operator-flushed unterminated line may require an
  inserted LF; `inserted_lf` records this normalization. Deferred page ejects are
  not discarded at a manual finish.
- Even **six native FF bytes are pagination**, never the reserved v1 report-end
  marker. No automatic guest/report-end inference is made.
- High/NUL bytes remain in native.bin and, where not delimiters, in v1 payload.
  EBCDIC, arbitrary ASA/FCB/channel semantics, native VT channel interpretation,
  overstrike rendering and pixel-exact historical layout are not implemented.
  The existing printable-ASCII PDF adapter remains a lossy derived view.

Maximum native line payload is 1 MiB minus one byte, matching the collector's
record limit. Longer records fault with native evidence retained as far as the
archive write succeeded; unbounded input is not accumulated in memory.

## Stop, faults and limits

Prefer to finish an intended report first, then stop the follower:

```sh
/home/fred/co-scientist-outputs/spoolripper/bin/lpnative stop
```

STOP/Ctrl-C never calls FINISH or guesses an end; a pending native tail remains in
the session archive. The collector remains running. Restart is a new explicit
session, not continuation/recovery. If the collector still has unclosed bytes,
resolve them deliberately before another follower can start.

Observed source disappearance, identity replacement or size regression faults
without following a new inode or rewinding. A truncate-and-regrow or in-place
rewrite between observations can evade these checks: this first version relies
on the append-only producer contract and is not an immutable-file attestation.
No rotation follower, durable restart offset, auto reconnect/replay, spool cleanup
or stale-socket removal is included. Investigate unexplained endpoints; do not
blindly unlink them or rerun a potentially completed FINISH after a timeout.

If RIP completion is uncertain, the sidecar faults; use collector history/inquiry
before deciding what happened. Stop the sidecar before a deliberate collector
ABORT CLOSE. Retained native/wire evidence remains separate; guest regeneration
is manual, never triggered by this tool. Slow storage can delay host controls;
this is not real-time or production crash-recovery software.

## Verification

`make test-native` runs 17 normalization fixtures at 90 split placements plus two
bound/sink checks, and nine synthetic regular-file integrations against the real
compiled collector. These cover raw all-byte preservation, CRLF/page handling,
partial lines/live append, explicit start-at-end, manual source-range cuts, no
EOF/six-FF/STOP job inference, and source identity/observed-size validation.
Strict and UBSan builds also rerun the original 30+4+4 core checks. Deployment
policy tests and renderer regressions remain separate. No live alpha/SIM990,
report-filename collision, crash, restart-tail, reconciliation or automatic
recovery acceptance test is claimed by these checks.

**Assistance:** Academia Co-scientist / Academia.edu, GPT-6.1 Sol, remote headless
Linux. Original TI/Dave Pitts and renderer contributors/notices remain unchanged.
