# Plain LP01: passive bridge, operator cuts

**Frederico Carlos Wilhelms · December 16, 2026**  
Academia Co-scientist / Academia.edu assistance · GPT-6.1 Sol, remote headless Linux

## Agreed checkpoint

Use the existing standard plain SIM990 LP01 output. Keep its driver and attachment unchanged. The sidecar feeds the serve-managed native channel; the ncurses operator decides report cuts. Interim lossy reports are accepted. **Consistency/reconciliation work waits until catalog recovery and Y2K are in place; only then revisit the low-level SIM990/LPDSR driver.** No further historical native-boundary reconstruction is a prerequisite for this interim workflow.

This replaces the mandatory quiet-boundary workflow in report18/MANAGED.md for **plain mode**. It does not authorize automatic data deletion, guest reprints, attachment changes or source rotation.

## Exact passive framing

LF delimits an input line. For each line:

- If its first byte is VT or FF, pass that byte as column1 and retain the rest.
- Otherwise prepend one SPACE, including an empty line or a line already beginning with a text SPACE. Existing indentation is payload and is preserved.
- Preserve CR, all interior VT/FF and other payload bytes. Do not fold CRLF, split at FF, turn FF into VT, count pages or interpret end markers in the sidecar.
- Leave an unterminated line pending at EOF. An explicit operator cut may add one LF to emit that partial line. EOF, idle time and control bytes never cut reports automatically.

Examples, where escapes denote byte values:

```text
input:  hello\r\n       wire:  SPACE hello\r\n
input:  VT page\n       wire:  VT page\n
input:  FF page\n       wire:  FF page\n
input:  a FF b\n        wire:  SPACE a FF b\n
input:  FF FF FF FF FF FF LF  -> unchanged; NOT automatic report end
```

VT/FF is special to framing **only when first in the LF-delimited line**. Interior controls remain payload; the sidecar does not move them into column1. This is not a physical-printer emulator. Presentation may be lossy, as accepted for this checkpoint.

The collector/render consumer, not the sidecar, interprets column1 pagination. Plain LP01's collector has automatic six-FF EOJ disabled. Other host v1 FIFO channels retain their existing protocol. New plain manifests identify `wire_protocol: native-plain/1`; `.wire` retains the passively framed bytes, not normalized v1 semantics. Native archives retain observed source bytes separately.

## Start and use

Choose the actual existing file the current simulator is writing. Do not change its attachment or blindly reuse an older recovery-instance path.

```sh
tools=/home/fred/co-scientist-outputs/spoolripper/bin
export LPRIP_LP01_NATIVE_SOURCE='/absolute/current/lp01.out'
export LPRIP_LP01_NATIVE_MODE=plain
export LPRIP_LP01_NATIVE_FROM=end
"$tools/lpnative" serve
```

Replace the source placeholder. `FROM=end` deliberately follows only bytes appended after startup: historical/unread bytes are intentionally not imported. This is the operator's lossy checkpoint choice, not verified recovery. Use explicit `beginning` instead only when an intentional whole-file import/reprint is desired. Neither choice resets or truncates the source. No QUIET assertion is required in plain mode.

`lpnative serve` is an alias that executes the sibling `lprip serve`, translating `--source/--from/--mode` to its native options. It starts one owning service, not a second follower. Equivalent arguments:

```sh
"$tools/lpnative" serve --source /absolute/current/lp01.out --from end
```

Do not run a separate `lpnative run`. In another terminal:

```sh
"$tools/lpnative" status
"$tools/lpnative" tui
```

`lpnative tui` executes the existing `lprip tui`. Its plain-mode controls are:

- `r`: cut the currently captured report, with no QUIET dialog.
- `n`: choose filename/directory and cut, with no QUIET dialog.
- `a`: explicit ABORT CLOSE confirmation and reason; no QUIET dialog.
- `u`: resume the coordinated host hold.
- `h`: open [grouped History](HISTORY.md) directly (no cursor prompt). Defaults: date groups DESC, jobs within each date DESC; `d` reverses groups and `t` independently reverses within-date order. `n` next page, `b` first, `r` refresh, `j/k` scroll, `q` back. Times are recorded UTC cut/creation times; unknown dates stay last, never replaced by file mtime.
- `i`: inquiry; `q` at the main screen leaves the UI without stopping capture.

CLI alternatives are `lpnative finish`, `lprip finish`, or the existing named RIP interface. `--quiet` remains accepted but is unnecessary in plain mode. A growing source does not cause SOURCE_NOT_QUIET/SOURCE_NOT_CAUGHT_UP refusal. The cut covers the current observed/forwarded prefix, not a certified guest report: source bytes not yet observed belong to later capture, and a partial line can be split by the operator's cut.

Basic bounded I/O/error handling, native archive preservation and the collector delivery acknowledgment remain; these are plumbing, not a crash-consistency/guest-completion guarantee. Real I/O or source-identity failures can still stop capture rather than read another file silently. No automatic report disposition, replay, reprint or restart is added.

## PDF consumer

Use the updated `cvtpdf` helper and C filter together. The helper reads the sealed report manifest and selects `sim990_1403_filter --native-plain` for `native-plain/1`. That flag accepts leading FF/VT as pagination and disables legacy six-FF report-end interpretation. The prt1403 Python renderer, fonts and historical paper/separator options are unchanged.

```sh
"$tools/cvtpdf" /absolute/published/report.lst
# Saved plain wire without its protocol manifest needs explicit selection:
bash /path/to/cvtpdf.sh --native-plain /absolute/published/report.lst
```

The helper still requires .wire/.READY and refuses existing derived outputs. Its ASCII view can replace nonprintable payload bytes with SPACE, including CR and interior controls. This is a documented lossy presentation, not an alteration of raw source or .wire. Do not use the old bare v1 filter on a new plain .wire; six native FF could otherwise be mistaken for a legacy separator.

## Compatibility and validation

Managed mode defaults to `plain`. Explicit `LPRIP_LP01_NATIVE_MODE=normalized` / `--native-mode normalized` retains the earlier CR/FF normalization and QUIET workflow for controlled legacy operation. Standalone `lpnative run` remains normalized; plain operation is managed by serve. Do not mix executable revisions.

New checks:8 passive fixtures at316 split placements +2 bound/sink checks;10 real-process plain tests including growing-source manual cuts, native serve/tui aliases, two ncurses workflows, unchanged source/archived bytes and no automatic six-FF cut;14 converter tests including protocol selection;17 filter tests plus10 actual-PDF tests. Earlier protocol/normalizer/normalized-service tests remain separate regressions. Test outcomes/build environment are recorded in the source commits and delivery report20.

No crash-recovery, consistency, throughput, native-driver or new alpha live-print acceptance is claimed. The user's successful alpha rebuild reported at12:19 applies to the preceding managed revision, not this new passive-mode revision.
