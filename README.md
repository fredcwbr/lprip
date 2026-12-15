# lprip — standalone C multi-LP spooler prototype

**Version 0.1.0-offline · December 15, 2026**

Project author/direction: **Frederico Carlos Wilhelms**. Implementation and documentation assistance: **Academia Co-scientist / Academia.edu, GPT-6.1 Sol**, remote headless Linux.

## Status: runnable offline implementation, not native SIM990 integration

This directory is the single Git project for the new independent accessory. It contains:

- A C11 collector with one process per printer, independent FIFOs, raw journals and control sockets.
- A streaming C decoder for the selected six-FF/VT carriage-control concept, with an explicitly chosen v1 record envelope.
- Automatic marked report cuts, environment-based names/paths, X/N/A templates and manual `RIP` through a CLI.
- A C **ncurses TUI**, independent of the collectors.
- Separate raw, decoded and header/body/trailer print-view artifacts with SHA-256 manifests.
- C parser tests and Python-standard-library orchestration of the **real compiled C service**.

**The offline harness assumes filename-collision handling and crash recovery; it does not test them.** The prototype has exclusive/no-replace publication and retains raw state, but **automatic crash reconciliation is not implemented**. A journal tail beyond the last recorded boundary causes a fail-closed `RECOVERY_REQUIRED` startup refusal. This is not production recovery acceptance. No working SIM990 configuration, native LPDSR, alpha executable or guest media is changed by this release.

## 1. Build and run the offline checks

Requirements: Linux/POSIX development environment, a C11 compiler, make, ncurses development headers/library and OpenSSL libcrypto development headers/library. Python 3 is used only to drive integration checks; production parsing, collection, naming and UI are C. No C++ or Python service is introduced.

From this directory:

```sh
make
make test
```

To keep generated binaries outside the project:

```sh
make test BUILD=/tmp/lprip-build
```

`make test` currently runs **30 C parser scenarios and four process/FIFO integration tests**. It does not run collision tests, crash injection or recovery tests. No results below imply those assumed facilities were verified. No throughput benchmark is included.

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

In the ncurses UI: **j/k** select a printer, **r** RIP using defaults, **n** prompt for filename/template and relative directory, **q** exit the UI. Exiting the UI does not stop collection. Ctrl-C in the service terminal requests an orderly supervisor/worker shutdown.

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

**Raw preservation** means exact capture of this augmented wire stream. It is not byte equality with the original guest output before a future SIM990 adapter adds/translates control. No such adapter is supplied here.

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

**Assumed and NOT TESTED by the separation harness:** filename-collision handling and crash recovery. Exclusive hard-link publication prevents overwriting an existing destination in the implementation, and generated names have bounded retries; no collision test is included. Crash recovery/reconciliation remains a service obligation outside this harness, **not an implemented automatic feature**. A noncommitted journal tail stops restart pending operator/developer resolution. Do not claim exactly-once recovery from this prototype.

Also deferred: SIM990 multi-device patch; native CRU/IRQ changes; LPDSR report-end patch; native-to-v1 encoding adapter; guest job metadata hook; BOJ/CONT protocol; automatic prt1403 PDF rendering; accounting; arbitrary ASA/FCB/channel support; structured CSV/TSV; production quota/backpressure policy and a public daemon installer. The ncurses control path has a finite socket timeout and is not a real-time UI.

This prototype is for isolated offline evaluation. It is not authorized to relax the accepted SIM990 regular-file startup guards or replace current printer output with a FIFO. Complete the next integration review before any native trial.

## 8. prt1403 and attribution

No upstream prt1403 code or fonts are copied here. The generated `.print.txt` is the intermediate interface for a later separately invoked renderer. Existing prt1403 interprets UTF-8 and page controls; binary/high-bit output needs an explicit derived encoding policy before it can be rendered. Do not pass `.wire` directly to an unmodified renderer and expect its six FFs to mean EOJ. No upstream GPL/font audit is claimed by this release.

Workflow/rendering inspiration: **Filip Pynckels**, prt1403 commit `48665d733849eb6dfee1a8529c280c3a0875cbb4`, and its acknowledged predecessor **Matthew R. Wilson's virtual1403**. Native system and simulator credit: **Texas Instruments, Dave Pitts and retained original contributors**. Historical presentation inspiration: IBM and Burroughs manuals identified in the parent investigation/comparison. **Ralph Benzinger's xdt99/xda99** is credited for the prior native-disassembly evidence, not used to build this C program.

This original accessory has not been assigned a redistribution license by the author in this delivery. Do not infer a license grant for original or upstream materials merely from attribution. The installed ncurses/OpenSSL libraries retain their separate terms. Assistance/model/environment acknowledgment above applies to this implementation, README and changelog; it is not an assertion of alpha or hardware execution.
