# lprip — standalone C multi-LP spooler prototype

**Version 0.5.0-grouped-history · December 17, 2026**

Project author/direction: **Frederico Carlos Wilhelms**. Implementation and documentation assistance: **Academia Co-scientist / Academia.edu, GPT-6.1 Sol**, remote headless Linux.

## Status: passive plain LP01 checkpoint; operator cuts

History now opens directly, grouped by UTC date, with **dates DESC and jobs within each date DESC** by default. `d` reverses date groups; `t` independently reverses the within-date order. `n` loads the next32 jobs; `b` returns to the first page; `r` refreshes from page1; `j/k` scroll; `q` returns. Choices last for the TUI session. Unknown dates remain in a final group. See [deployment/HISTORY.md](deployment/HISTORY.md).

Times still come from recorded report `host_seal`, abort `host_closed`, or older report `host_start`; missing/unreadable timestamps remain `unknown`, never file mtime. The new `lprip history` / HISTORY API supports both sort directions with order-bound cursors. Legacy LIST retains its job-token ordering/cursors. Existing manifests are read only; no migration, source/capture/cut or renderer behavior changes.

The author clarified the interim scope at12:19UTC: standard plain LP01, passive column1 SPACE insertion except existing leading VT/FF, no CR/VT/FF interpretation in the sidecar, no automatic report cuts, and knowingly lossy output accepted. Consistency and low-level driver work wait until catalog recovery AND Y2K are in place. **Managed input now defaults to plain.** See [deployment/PLAIN.md](deployment/PLAIN.md). `lpnative serve` / `lpnative tui` alias the existing owning service/UI; plain TUI cuts have no QUIET dialog. An explicit normalized mode preserves the earlier behavior.

The passive0.4.0 revision was installed/rebuilt and passed all reported host suites on alpha, confirmed by the author on Dec16 at13:42UTC; the installer started no persistent service. The author also confirmed0.4.1 History timestamps on alpha on Dec16 at14:54UTC (record23). This0.5 grouped-History update is separately cloud-tested, not yet installed on alpha. The stricter handover text below describes the previous normalized workflow, not a prerequisite for the accepted lossy plain checkpoint.

The Dec15 baseline captured a real SYS300 log, published it and rendered the author-approved 1403-style PDF (project records16/17). Serve integrates native lifecycle and CLI/ncurses cuts. Read [deployment/PLAIN.md](deployment/PLAIN.md) for the current passive/operator workflow; [deployment/MANAGED.md](deployment/MANAGED.md) retains architecture and legacy normalized guidance. **SIM990/LPDSR and consistency work remain deferred until catalog recovery AND Y2K.** Do not replace executables while the host service is running.

This directory is the single Git project for the new independent accessory. It contains:

- A C11 collector with one process per printer, independent FIFOs, raw journals and control sockets.
- A streaming C decoder for the selected six-FF/VT carriage-control concept, with an explicitly chosen v1 record envelope.
- Automatic marked report cuts, environment-based names/paths, X/N/A templates and manual `RIP` through a CLI.
- A C **ncurses TUI**, independent of the collectors.
- Separate raw, decoded and header/body/trailer print-view artifacts with SHA-256 manifests.
- C parser tests and Python-standard-library orchestration of the **real compiled C service**.

**The offline separation harness assumes filename-collision handling and crash recovery; it does not test them.** Automatic crash reconciliation remains unimplemented. Version 0.2 adds explicit operator disposition instead: an unresolved startup tail is quarantined in FAULT while the host control endpoint remains available. `ABORT CLOSE` retains the raw range, writes an ABORTED action and leaves that virtual printer HELD. The operator must explicitly RESUME at a quiet, known next-record boundary. This is not automatic recovery or power-loss acceptance. No working SIM990 configuration, native LPDSR, alpha executable or guest media is changed.

## Read-only native LP01 backend

With `LPRIP_LP01_NATIVE_SOURCE` and explicit `LPRIP_LP01_NATIVE_FROM`, `serve` owns the C adapter and routes both public control paths through it. `lpnative finish --quiet` and `lprip finish --quiet` use the same tail flush/collector byte fence. ncurses asks for QUIET; native ABORT CLOSE pauses both host components until RESUME. Native status is included in ordinary status/inquiry. No source writes, guest completion/reprint or native FF/EOF job inference is introduced. Driver work is separate and deferred.

[deployment/MANAGED.md](deployment/MANAGED.md) is the current operating guide. [deployment/NATIVE.md](deployment/NATIVE.md) describes the preserved standalone legacy mode; do not run it alongside managed mode. A `cvtpdf` helper converts sealed .wire artifacts using the existing renderer, without changing the approved historical presentation or silently overwriting older PDFs.

## Local deployment package

For Frederico's selected `/home/fred/co-scientist-outputs/spoolripper` workspace and
`/home/fred/co-scientist-outputs/projectPurge/spoolripper` expendable tree, see
[deployment/README.md](deployment/README.md). The historical one-ZIP deliveries restore both
Git histories, build/test locally and supply launchers. The Dec16 correction is an incremental Git-bundle update to the same checkout; it does not replace or repack those ZIPs. It neither configures
SIM990 nor starts a permanent service. The corrected installer keeps retained
runtime data at `/home/fred/co-scientist-outputs/tmspool/spoolripper`, on the
approved non-`sync` mount, with a kernel-FD mount-policy check at setup and launch.
Private test fixtures also use that mount, not synchronous coSci. The incremental
fsfix updater fast-forwards the existing checkout without resetting local work.
No existing LP01 files, old spool roots or mount settings are changed.

## 1. Build and run the offline checks

Requirements: Linux/POSIX development environment, a C11 compiler, make, ncurses development headers/library and OpenSSL libcrypto development headers/library. Python 3 is used only to drive integration checks; production parsing, collection, naming and UI are C. No C++ or Python service is introduced.

From this directory:

```sh
make
make test test-operator test-native test-managed test-plain test-history test-pdf-helper
```

To keep generated binaries outside the project:

```sh
make test BUILD=/tmp/lprip-build
```

`make test` runs **30 C parser scenarios and four process/FIFO integration tests**. The separate `make test-operator` target adds **four live operator-command checks**, without restart-tail fixtures, crashes, reconciliation or collision scenarios. These exercise host abort/hold/resume, finish/complete aliases and history/inquiry. Neither target establishes production recovery. No throughput benchmark is included.

## 2. Start an isolated service

The service requires an explicit root (`--root` or `LPRIP_ROOT`), owned by the current user and private, mode 0700. It creates missing directories with mode 0700 and files with mode 0600. Do not point it at an existing accepted printer file or use this as an alpha deployment command.

Illustrative host commands, using a **new, short, isolated directory**:

```sh
build/lprip serve --root /tmp/my-lprip-demo --printers LP01,LP02
```

The service stays in the foreground. In another terminal:

```sh
build/lprip status --root /tmp/my-lprip-demo --printer LP01
build/lprip tui --root /tmp/my-lprip-demo --printers LP01,LP02
```

In the ncurses UI: **j/k** select a printer, **r** finish/RIP using defaults, **n** prompt for filename/template and relative directory, **a** ABORT CLOSE (requires typing that confirmation, then a reason), **u** RESUME, **h** paged history, **i** job/current-state inquiry, **q** exit. Inquiry viewers use j/k to scroll and q to return. Exiting the UI does not stop collection. Ctrl-C in the service terminal requests orderly supervisor/worker shutdown.

Linux Unix-domain socket pathnames are limited: `<absolute-root>/.run/<printer>.sock` must fit in 107 bytes. Do not run the service using this long documentation-folder path as its runtime root. The tests automatically use private short-lived roots under `/tmp`.

Endpoints are `<root>/.run/LP01.fifo`, `LP02.fifo`, etc. Each channel permits **one producer**. The collector keeps its FIFO open; closing a producer does not end a report. No FIFOs are attached to a simulator by these commands.

## 3. Implemented wire profile v1

The author selected the semantic protocol. The following **variable-length, LF-delimited record envelope is an implementation choice for this offline prototype**, not a claim that the author had settled fixed versus variable records or that existing LPDSR already emits it.

```text
normal record : 20 <payload bytes other than LF> 0A
new-page line : 0B <payload bytes other than LF> 0A
report end    : 0C 0C 0C 0C 0C 0C 0A
```

Hex values: SPACE=20, VT=0B, FF=0C, LF=0A. Report-end recognition occurs **only at a record boundary/in the reserved control context**. The report-end control record is a special record, not six bytes packed into an ordinary one-byte field. All six FF bytes and its terminating LF must arrive before a cut. Silence, EOF and a partial marker do not substitute for it.

A normal record decodes to its payload plus LF. A VT record decodes to FF, its payload and LF. The report-end record is framing and produces no blank pages in the decoded body. Six FF bytes inside a SPACE-prefixed payload are ordinary payload, not a report cut. Other leading controls are rejected in this first profile rather than guessed. ASA `0`, `1`, `+`, channel maps and native CR/LF normalization are **not implemented**.

Payload may contain NUL, high bytes, CR and FF; LF is the record delimiter. All 256 values occur in valid test streams because LF is present as framing. This is not unrestricted binary payload framing: literal payload LF must be represented as a new record, or a future escaped/length-delimited profile must be specified. Records are bounded to 1 MiB including the leading control and excluding LF. Wider-than-132 records are preserved, not silently truncated. Physical print width is a renderer policy, not a transport truncation rule.

**Raw preservation** means exact capture of this augmented wire stream. It is not byte equality with the original guest output before a future SIM990 adapter adds/translates control. The optional `lpnative` regular-file sidecar now supplies the explicitly documented native-to-v1 derived view and retains its original observed native stream separately; see `deployment/NATIVE.md`.

For a synthetic ASCII example only, a shell can send:

```sh
printf ' First report\n\013Second page\n\014\014\014\014\014\014\n' > /tmp/my-lprip-demo/.run/LP01.fifo
```

This is not a guest job or a native LPDSR test. The marker travels in order with payload, so this automatic cut needs no separate offset-fence channel. Producer buffering still affects how soon it reaches the receiver.

## 4. RIP CLI

```sh
build/lprip rip --root /tmp/my-lprip-demo --printer LP01
build/lprip rip --root /tmp/my-lprip-demo --printer LP02 'monthly-NNNNNN.rpt' 'exceptions/2026'
build/lprip rip --root /tmp/my-lprip-demo --printer LP02 - 'exceptions/2026'
```

Bare RIP uses defaults. `-` selects the default filename while overriding the directory. An empty active segment returns `NO_DATA`. Manual RIP snapshots records already received/parsed; it does not claim guest completion or drain another process's userspace buffer. To avoid inventing record continuation semantics, this prototype rejects manual RIP in the middle of a record with `INCOMPLETE_RECORD`. Send the rest of that record or its explicit end marker; do not truncate the raw journal.

Explicit names and directories are sent as data, without shell evaluation inside lprip. Only relative destination directories beneath the root are supported. ASCII safe-name restrictions apply to directory components and expanded basenames. Absolute overrides, arbitrary metadata expressions and names containing spaces are not supported in v0.1. The description may contain spaces.

## 4a. Host spool control: operator disposition

These commands act on the selected **host virtual printer**, not on a SIM990 job-control interface:

```sh
build/lprip ABORT CLOSE --root /tmp/my-lprip-demo --printer LP01 'operator will regenerate the listing manually'
build/lprip list --root /tmp/my-lprip-demo --printer LP01
build/lprip inquire --root /tmp/my-lprip-demo --printer LP01 JOB-TOKEN
build/lprip resume --root /tmp/my-lprip-demo --printer LP01
build/lprip finish --root /tmp/my-lprip-demo --printer LP01
build/lprip complete --root /tmp/my-lprip-demo --printer LP01
```

Replace JOB-TOKEN with a returned `abort-<32 hex>` or `report-<32 hex>` identifier.
`inquire` without a token returns current LP state. `list [AFTER-JOB-TOKEN]` returns
up to 32 entries in lexical token order, **not chronological order**, plus a `next`
cursor; repeat using that cursor. Inspect manifest sequence/time for chronology.
History includes retained partial transaction/action intents as well as closed
jobs. `ready_present` means file presence only, not validated publication or crash
reconciliation. Inquiry includes checkpoint/published offsets; inspect READY,
manifest, ranges/hashes and actual artifacts before deciding to regenerate output.
Very large/unavailable manifests return an explicit error rather than truncation.

`finish` and `complete` are aliases for ordinary RIP: they seal already parsed,
complete records as a **host snapshot**, with application exit still unknown.
They do not force malformed/incomplete data into a supposedly successful listing.
An already sealed job remains immutable; ABORT CLOSE addresses the currently
unresolved range, not retrospective deletion of earlier reports.

### ABORT CLOSE

1. Persist HOLD for this virtual printer; stop normal parsing.
2. Drain at most 1 MiB of currently queued FIFO input into the raw journal, without
   interpreting it. If input is still arriving, return INPUT_BUSY_RAW_RETAINED and
   remain HELD. Quiesce the producer and explicitly retry; no journal byte is erased.
3. Retain the unresolved range in `.spool/<LP>/actions/<ID>/wire`, with a separately
   labeled unverified decoded `body-prefix`, SHA-256 values, reason (up to 512 bytes),
   owner UID, host time and preexisting fault in `action.json`. This is an abort
   record, **not** a normal report/print view.
4. Advance the host closed-through checkpoint, reset the parser at that exact raw
   offset, write the action's READY last and stay HELD. The last normally published
   offset is retained separately.

Raw journals, existing reports and partial artifacts are never deleted by this
command. A zero-byte close is permitted and recorded as an administrative action.
Partial-publication artifacts are not undone: manual reconciliation/reprinting
can otherwise duplicate already visible output. Multi-file state updates are not
one atomic transaction, and interrupted operator actions still require inquiry.
A control timeout is ambiguous: inquire/list before retrying rather than assuming
the operation failed.

### RESUME and guest separation

RESUME refuses unresolved data, a fault, a partial parser record or queued FIFO
input. After successful ABORT CLOSE, quiesce the old producer and establish the
next valid record boundary before resuming. If old queued bytes remain, another
explicit ABORT CLOSE can retain/close them before RESUME. HOLD is persisted.
A continuously active producer cannot be assigned a safe new-job boundary by
this command; operator coordination is required.

No guest status, native completion acknowledgment or automatic reprint is sent
to SIM990. If the guest has already finished normally, aborting its host spool
copy does not retroactively change that guest result. The user may manually
regenerate it on SIM990. Unreceived bytes and FIFO backpressure mean the host
cannot universally certify that an arbitrary producer already finished.

On startup, `journal size > closed checkpoint` now starts an inquiry-capable,
quarantined LP rather than terminating its worker; no replay occurs. A checkpoint
beyond the journal or unreadable/corrupt state still needs manual investigation.
This startup-tail branch is **not crash/recovery-tested by these harnesses**.

## 5. Implemented environment settings

Global `LPRIP_<KEY>` and per-printer `LPRIP_LP01_<KEY>` settings are read by each worker. Per-printer values win. These keys are implemented:

| Key | Default / meaning |
|---|---|
| `ROOT` | Required explicitly; no implicit live output destination |
| `PRINTERS` | `LP01`; comma-separated IDs, maximum 16; `--printers` overrides |
| `DEFAULT_PRINTER` | `LP01`; `--printer` overrides |
| `FILENAME` | `lp-{printer}-NNNNNN-XXXXXX` |
| `FILEPATH` | `reports/{printer}/{date}` relative to root |
| `EXTENSION` | `.txt`; allowed `.txt .lst .rpt .csv .tsv` |
| `FORMAT` | `raw`; alternatively `decoded` |
| `DESCRIPTION` | `Unclassified printer output` |
| `USER` | Omitted by default; optional environment-supplied label, never authenticated guest identity |

X runs of at least three generate `[A-Za-z0-9]`; A runs generate `[A-Z]`; N runs use a persistent per-printer sequence padded to their width. A sequence never wraps. Repeated N fields use the same number. Backslash quotes a template character. Supported tokens are `{printer}`, `{date}`, `{time}`, `{epoch}`. Token values are not rescanned for random/sequence placeholders. Date/time expansion uses host UTC **at seal time** in this prototype. `{epoch}` is the worker-session ID; byte offsets address the continuous per-printer journal, not a resetting per-session stream.

The original design's other proposed environment switches are not implemented configuration. In particular, there is no idle/eof boundary mode, background renderer, configurable batching/retention policy or daemon reload. The working example environment in the parent folder is updated for this implemented subset. CLI arguments override root/printer selection; RIP overrides the current name/path.

A `.csv` or `.tsv` suffix is only a label: no structured exporter is supplied. The manifest records `format=raw` or `decoded`, not a false CSV/TSV claim.

## 6. Output and preservation

For a requested name `listing-000001.txt`, the output directory receives:

- `listing-000001.txt` — exact wire if FORMAT=raw; decoded body if FORMAT=decoded.
- `.wire` appended — exact segment bytes, including a received end-marker record.
- `.body` appended — decoded listing without the carriage-control prefix/end marker.
- `.header.txt` and `.trailer.txt` appended — generated identification pages.
- `.print.txt` appended — header, FF, decoded body, trailer, with controlled page advances.
- `.json` appended — manifest with report UUID, printer, persistent sequence, byte ranges/counts, wire/body/report SHA-256, host UTC times and boundary provenance.
- `.READY` appended — final publication indicator containing the report UUID.

The canonical retained transaction is under `.spool/<LP>/transactions/<UUID>/`; the complete incoming journal is `.spool/<LP>/journal.bin`. Published artifacts are hard links to immutable transaction files, so publication destinations must be on the same filesystem as the transaction directory in v0.1. No raw journal or completed transaction is automatically deleted. Readers must validate READY against the manifest/expected artifacts; the flat artifact set is not collectively atomic.

The print view adopts the approved IBM/Burroughs identification/lifecycle synthesis. It does not print account/charge fields. Optional user labels are marked as supplied, not verified. The trailer says whether a control-column marker or manual snapshot caused the cut; it never infers application success. There is no automatic CONT/recovery view yet because automatic continuation recovery is not implemented. Historical rationale and credits are in the parent comparison document.

The service uses checked write loops, targeted regular-file fsync and directory fsync at publication, not per-byte global sync. No storage hardware/power-loss guarantee follows. A worker that encounters a parser/storage/publication error enters FAULT and stops draining that LP, retaining raw data; it does not silently drop data or claim successful output. Each printer has a separate worker process, but shared filesystem latency can still affect both.

## 7. Explicit assumptions and limits

**Assumed and NOT TESTED by the separation harness:** filename-collision handling and crash recovery. Exclusive hard-link publication and bounded generated-name retries exist; no collision test is included. Automatic crash reconciliation remains unimplemented. An unresolved startup tail is quarantined with operator controls available; explicit ABORT CLOSE supplies a human disposition, not automatic replay or exactly-once recovery. Direct live-command checks do not establish crash-tail restart, interrupted-action durability or publication reconciliation.

Also deferred: SIM990 multi-device patch; native CRU/IRQ changes; LPDSR report-end patch; guest-aware automatic EOJ fencing (the read-only regular-file native-to-v1 sidecar now exists); guest job metadata hook; BOJ/CONT protocol; automatic prt1403 PDF rendering; accounting; arbitrary ASA/FCB/channel support; structured CSV/TSV; production quota/backpressure policy and a public daemon installer. The ncurses control path has a finite socket timeout and is not a real-time UI.

Do not relax the accepted SIM990 regular-file startup guards or replace current printer output with a FIFO. The optional sidecar leaves that regular-file attachment intact and reads only; a live trial still requires the actual source filename, explicit starting boundary and cooperative producer contract in `deployment/NATIVE.md`. No source or live configuration is changed by installation.

## 8. prt1403 and attribution

No upstream prt1403 code or fonts are copied here. The generated `.print.txt` is the intermediate interface for a later separately invoked renderer. Existing prt1403 interprets UTF-8 and page controls; binary/high-bit output needs an explicit derived encoding policy before it can be rendered. Do not pass `.wire` directly to an unmodified renderer and expect its six FFs to mean EOJ. No upstream GPL/font audit is claimed by this release.

Workflow/rendering inspiration: **Filip Pynckels**, prt1403 commit `48665d733849eb6dfee1a8529c280c3a0875cbb4`, and its acknowledged predecessor **Matthew R. Wilson's virtual1403**. Native system and simulator credit: **Texas Instruments, Dave Pitts and retained original contributors**. Historical presentation inspiration: IBM and Burroughs manuals identified in the parent investigation/comparison. **Ralph Benzinger's xdt99/xda99** is credited for the prior native-disassembly evidence, not used to build this C program.

This original accessory has not been assigned a redistribution license by the author in this delivery. Do not infer a license grant for original or upstream materials merely from attribution. The installed ncurses/OpenSSL libraries retain their separate terms. Assistance/model/environment acknowledgment above applies to this implementation, README and changelog; it is not an assertion of alpha or hardware execution.
