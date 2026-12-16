# Serve-managed native LP01 — architecture and legacy normalized workflow

**12:19UTC scope clarification / version0.4:** [PLAIN.md](PLAIN.md) is the current checkpoint guide. Managed input defaults to a passive column1 bridge with operator-driven cuts, no QUIET dialog and accepted interim loss. The QUIET/boundary-reconstruction requirements below belong to explicit `NATIVE_MODE=normalized` and the preceding revision; they are not gates for plain mode. Consistency and SIM990/LPDSR work are deferred until catalog recovery AND Y2K.

Frederico Carlos Wilhelms · Academia Co-scientist / Academia.edu assistance · GPT-6.1 Sol, remote headless Linux.

## Scope and status

`lprip` 0.3.0-native-service manages a C `lpnative` 0.2.0-managed-native backend for one explicitly chosen regular LP01 file. Native lifecycle, CLI and ncurses dispositions now share the server's public control path. The renderer remains a separate, manual sealed-report operation. Other configured host LPs remain independent v1 FIFO channels; they do not create native SIM990 devices.

This is a host-only correction. **No SIM990 executable/configuration, LPDSR, guest media, attachment, catalog-recovery process or source printer file is modified. SIM990/LPDSR driver work remains deferred pending catalog recovery.** The Dec15 live demonstration/paper remains a preserved baseline, not proof this revision was deployed on alpha.

## Architecture and controls

```text
SIM990 -> existing private native regular file (unchanged)
                         | read-only observation
lprip serve --+--> lpnative run --managed -> v1 FIFO
             +--> LP01 collector worker -> sealed artifacts
             +--> public LP01 and native controls
                        ^                 ^
                 lprip CLI/ncurses   lpnative client
```

Public `.run/LP01.sock` routes cut/abort/resume through the native adapter, not directly to the collector. Public `.run/native-LP01.sock` serves the native clients through the same supervisor. `.run/collector-LP01.sock` and `.run/adapter-LP01.sock` are internal same-UID backend endpoints; never use them for operator commands. This is a private trusted-UID control namespace, not a security boundary against the account owner.

Separate backend processes are necessary: the adapter must still query and fence the collector while the public request waits. A collector synchronously waiting on an adapter that calls that same collector would deadlock.

- Native FINISH/RIP/COMPLETE and ABORT CLOSE require an explicit quiet assertion for **each disposition**. Unconfirmed public raw RIP/FINISH/COMPLETE/ABORT requests are refused, before flushing or publishing.
- Native cuts flush the pending line/CR/page, deliver the derived stream, wait for the collector's expected byte/record fence, recheck the source, and only then request publication. The quiet assertion is the operator's, not an automatic guest-stdio/EOJ detector.
- Native ABORT CLOSE uses the same fence, retains the aborted host range and leaves **both collector and adapter HELD**. The adapter pauses source consumption, not the guest writer. Bytes appended while held remain in the source until explicit RESUME. Source identity/size checks continue; rotation and rewrite remain unsupported.
- RESUME clears the collector hold through the adapter, then continues from its current observed source offset. It does not rewind, reread or reprint.
- Native STATUS is included under `native` in ordinary `lprip status`; top-level collector counters remain available. A native fault makes the combined top-level status FAULT. ncurses displays native pending state and its inquiry view shows the full reply.
- TUI `r`/`n` asks the operator to type `QUIET`. `a` asks for `ABORT CLOSE`, a reason, then `QUIET`; `u` routes RESUME through the adapter. `h` and `i` route history/inquiry to the collector.
- `lpnative stop` is refused in managed mode. Stop the owning `lprip serve` process deliberately. On orderly server termination, the adapter stops first and records pending state, then collectors synchronize and stop. **Shutdown never seals a report.** Unexpected child exit stops owned children rather than auto-restarting/replaying them.

The standalone `lpnative run` interface remains for controlled legacy use, described in NATIVE.md; do not run it beside a managed instance. A separate legacy sidecar does not retroactively integrate an old collector's controls.

## Explicit configuration (not an automatic attachment)

Choose the **current** private asynchronous target from the existing recovery setup/status. Do not copy a historical session pathname or use the shared primary lp01.out. Source selection is now actually read by `serve`, not merely shell expansion into a manually launched follower.

```sh
# Example variables, not an instruction to start during the active recovery.
export LPRIP_LP01_NATIVE_SOURCE='/absolute/current/private/lp01.out'
export LPRIP_LP01_NATIVE_FROM='beginning'
# beginning is ONLY for an intentional new, previously unimported source.
/home/fred/co-scientist-outputs/spoolripper/bin/lprip serve
```

Alternative arguments override those source/start ENV values:

```sh
.../bin/lprip serve --native-source /absolute/current/private/lp01.out \
  --native-from beginning
```

The `.../bin` abbreviation above is explanatory, not a literal executable path. Use the installed path in the first example.

`LPRIP_LP01_NATIVE_FROM` is mandatory whenever a native source is enabled. Only `beginning` and `end` are accepted. `end` additionally requires `--quiet` at serve startup or `LPRIP_LP01_NATIVE_QUIET=1`. This is a deliberate start-at-end, not automatic checkpoint restoration. Startup `QUIET=1` does **not** waive the quiet assertion on later cuts. An absolute existing regular source, LP01 in the printer list and a READY, closed collector are required. HELD/FAULT/unclosed startup state is not cleared automatically.

Existing generated launchers reload config.env. Per-LP exports survive the existing default global settings; persistent per-LP entries may instead be deliberately added to config.env. Existing configuration is never rewritten by the updater. Leave the native fields unset for pure FIFO operation. Do not put the example placeholder into a production config.

## Deliberate handover from the running Dec15 prototype

**Do not rebuild while the old collector/follower are running.** Old/new client protocols are not a supported mixed-version deployment. The updated installer refuses any runtime control endpoint (live or unexplained stale) or held host lock; it never stops a process, removes a socket, rotates a source or reconciles state. This is a point-in-time check: do not launch host processes during the build.

Before changing alpha:

1. Leave the simulator and its attachment alone. Arrange a genuinely quiet/flushed printer boundary using the existing recovery workflow; this is not permission to restart the guest.
2. Using the **old installed tools**, query the current source/session, perform an intended `lpnative finish --quiet` if there is unclosed output, and retain the PUBLISHED receipt/status. Record source device/inode, captured-through offset, pending flags and fault. Pending wire/line/CR/page must be clear. An empty subsequent NO_DATA is not a replacement for the earlier publication receipt.
3. Only with operator approval, stop the **host follower** using old `lpnative stop`, then end its owning host collector/supervisor. Do not stop SIM990. Do not truncate/purge any file or delete a socket to pass the check.
4. Confirm no new native bytes appeared after the last published cut. If the current source identity/size no longer matches the recorded boundary, **pause**: do not guess `end`, replay from `beginning`, or remove retained state. No automatic offset/restart reconciliation is provided.
5. Apply the reviewed Git bundle to the existing checkout and run its guarded `deployment/install-local.sh --rebuild`. Keep host processes stopped for the entire update. Existing config and guarded launchers are preserved; only the absent `bin/cvtpdf` launcher is added. The user's runtime `cvtpdf.sh` is not overwritten.
6. At the still-quiet, independently checked end boundary, explicitly configure the same current source with `FROM=end` and `QUIET=1`, then start **only `lprip serve`**. Do not launch a separate `lpnative run`. Query both clients and confirm `managed:true`, correct source/identity/start offset and cleared pending state before continuing normal printer activity.

The service does not atomically prove that the producer remained quiet across this manual handover. If that cannot be ensured, do not proceed with start-at-end. Driver-level ordering/completion work remains deferred.

## Normal commands after managed activation

```sh
tools=/home/fred/co-scientist-outputs/spoolripper/bin
"$tools/lprip" status --printer LP01
"$tools/lpnative" status
# Operator first confirms intended guest output is flushed and quiet:
"$tools/lpnative" finish --quiet
# Or, the same coordinated cut via the main client:
"$tools/lprip" finish --printer LP01 --quiet
# Naming override (ordinary per-LP defaults still apply when omitted):
"$tools/lpnative" finish --quiet chosen.lst reports/LP01/chosen
# Optional host disposition; no guest status/reprint operation:
"$tools/lprip" ABORT CLOSE --printer LP01 --quiet 'operator reason'
"$tools/lprip" resume --printer LP01
"$tools/lprip" tui
```

Commands are alternatives, not a script to run repeatedly against the same report. Use the exact returned `collector_receipt.path` for conversion. Any timeout/uncertain response requires inquiry, not automatic retry of a disposition.

## Corrected sealed-report PDF helper

`bin/cvtpdf` launches the tracked `deployment/cvtpdf.sh`, with the configured runtime guard. It is separate from stream cutting; it accepts a published report (or its .wire path), requires the .wire and .READY companions, and never reads the live native file.

```sh
# The exact absolute .lst path from the receipt is the least ambiguous choice:
"$tools/cvtpdf" /absolute/path/from/the/receipt/report.lst
# Or basename with the recorded UTC directory date:
DT=20261215 BASEDIR=LP01/clone-test \
  "$tools/cvtpdf" actual-report-name.lst
# Optional desktop display (EVC=1 is equivalent):
"$tools/cvtpdf" --view /absolute/path/from/the/receipt/report.lst
```

Fixes relative to the supplied script: use a nonempty argument; use one resolved filename instead of the F/FI mismatch; close the message quote/if; quote expansions; remove the invalid bare semicolon; default variables without mutating them; use UTC dates to match collector directories; and pass `report.pdf`, not `report.lst.pdf`, to evince. Legacy `FI` and `F` fallbacks remain supported. Explicit `EVC=0` disables viewing.

The helper runs the same C v1 filter and `prt1403 -e --report-trailers`; it changes neither approved green-bar rendering nor the upstream candidate. It prepares derived outputs in a private sibling directory, then publishes with no-replace hard links. Shell `noclobber` alone would not protect the renderer's own `-o` file. Existing .1403.txt/PDF files are refused without alteration; the already-rendered live demo will intentionally be refused. Two-file publication is not one atomic transaction: a completed .1403.txt may remain if the final PDF link fails. No automatic overwrite/cleanup/retry policy is inferred.

## Validation and remaining limits

Cloud strict and UBSan runs pass: original30 C protocol cases,4 separation tests,4 operator tests;17 native fixtures at90 split placements+2 bound/sink checks;9 legacy sidecar integrations;16 managed-service checks including two real ncurses PTY workflows and read-only build safety. Eleven converter-orchestration tests use fake filter/renderer/viewer (not PDF visual validation). The unchanged renderer separately passes13 filter and10 actual-PDF tests. Actual mount guard:14 checks. A separate actual-renderer run passed synthetic native52 bytes → derived54 bytes → a four-page PDF. Two disposable guarded installer/rebuild runs also passed all suites; configuration, existing launchers, unrelated untracked notes and a dummy user runtime cvtpdf.sh were unchanged. A guarded serve→native-cut→cvtpdf→real-renderer run passed, and attempting a rebuild during that running fixture was refused before client replacement. The sandbox mount was /tmp, /dev/vdb, ext4—not alpha's tmspool deployment. No test logs/build artifacts are stored in this source tree; commit summaries and project report18 retain the results.

No alpha deployment/live acceptance is established by those cloud tests. No collision/crash/replay/restart-reconciliation acceptance, throughput benchmark or guest EOJ/application-success claim is made. Exact original native preservation, bounded normalization, no rotation/rewrite following, no source modification and no automatic native EOJ remain the earlier contracts. Source growth during HOLD is not stopped and must remain append-only until RESUME. A faulted adapter does not offer automatic recovery via ABORT/RESUME. Native multi-printer devices, simulator/LPDSR changes and catalog work remain outside this correction.
