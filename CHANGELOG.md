# Changelog

## 0.5.0-grouped-history — December 17, 2026

- Group TUI History by recorded UTC date. Default newest dates first, newest jobs first within each date. Independent `d`/`t` toggles reverse groups/within-group times; preferences last for the TUI session and sort changes return to page1.
- Replace the raw JSON/cursor-prompt History screen with date headings and readable per-job rows. `n` next32 jobs, `b` first page, `r` refresh from page1, `j/k` scroll, `q` back; inquiry remains available from the main screen. Unknown dates are always grouped last; equal timestamps use ascending job-token ties.
- Add `lprip history --date-order desc|asc --time-order desc|asc [CURSOR]` and HISTORY control verb, proxied through the managed collector. Sort globally before paging using bounded32-row selection per scan; cursors bind both orders plus timestamp/token, including unknown-time pages. Legacy LIST ordering/cursors remain unchanged.
- Existing recorded cut/creation fields and read-only metadata handling remain; no archived job migration, source/control-byte processing, cut/abort policy, renderer or driver change. Guarded rebuild now includes6 grouped-history tests covering all4 order pairs, multi-page traversal, unknown-date paging, ties, compatibility, malformed cursors, printer isolation, unchanged saved metadata and2 real ncurses navigation/toggle workflows. Existing native ncurses test also exercises managed HISTORY proxying.

Validation completion for0.5: full strict/UBSan suites and guard14 passed. Two paired disposable-clone guarded rebuilds included the new History tests and preserved config, every launcher, untracked notes and the user-owned runtime-script sentinel. Installed managed HISTORY passed default DESC/DESC and explicit ASC/ASC with unchanged sealed metadata; native manual-cut→consumer→actual PDF and live-build-refusal checks also passed. Sandbox `/tmp` on `/dev/vdb` ext4 only, not alpha installation or live-source acceptance.

## 0.4.1-history-time — December 16, 2026

- Add each job's recorded UTC timestamp to TUI History and the additive LIST response. Reports use `host_seal` (cut/publication); ABORT CLOSE jobs use `host_closed`. Older reports may fall back to recorded `host_start`; unavailable/unreadable metadata displays `unknown`, never file mtime or the current time.
- History labels UTC and places timestamp first on each job entry. Expose `timestamp_source`; keep token ordering,32-entry pagination/cursors and inquiry unchanged. Read existing manifests without rewriting/migrating archives. Ignore nested/escaped text pretending to be a timestamp key.
- Add metadata/old-job/mtime compatibility coverage and exercise timestamp display in the actual native ncurses History workflow. Operator suite now5 tests; all passive/normalized/protocol/converter regressions retained. No capture/cut protocol, sidecar, renderer, source or guest change.

## 0.4.0-plain-operator — December 16, 2026

- Adopt the author's12:19 clarified checkpoint: standard plain LP01 and deliberately lossy operator-managed reporting; defer consistency and SIM990/LPDSR work until catalog recovery AND Y2K.
- Managed default `NATIVE_MODE=plain`: LF framing only; prepend SPACE unless first byte already VT/FF; preserve CR/interior controls verbatim, no CRLF folding, page counting, FF splitting/translation or EOJ interpretation in the sidecar. EOF does not flush; explicit cut may terminate a partial line with one LF.
- Plain collector accepts leading FF/VT pagination and disables reserved six-FF automatic EOJ. Preserve this mode after ABORT/resume. Label manifests `wire_protocol=native-plain/1`. Other FIFO v1 channels are unchanged.
- Plain CLI/TUI cuts are manual and need no QUIET dialog/attestation or caught-up/quiet-source proof. The forwarded current prefix still receives an internal collector delivery acknowledgment, not a guest/consistency guarantee. Explicit normalized mode retains the previous behavior/tests.
- Add `lpnative serve` and `lpnative tui` aliases to the same owning lprip service/UI. Native serve requires a source; explicit beginning/end is still the operator's selection, not recovery.
- Updated sealed PDF helper reads protocol metadata and selects the companion C filter's `--native-plain` mode; no six-FF renderer separators in plain mode. Python prt1403 renderer/fonts/paper options are untouched. Explicit flag supports saved plain wire.
- Add8 passive fixtures/316 split placements+2 bounds/sink checks,10 plain process checks incl2 real ncurses workflows; preserve normalized regressions. Converter14 and filter17/PDF10 checks. Commit summaries record strict/UBSan and actual pipeline/deployment checks actually run; no native-driver, crash/replay/consistency acceptance.

Validation completion for0.4: two guarded installer/rebuild runs in paired disposable Git clones preserved config, every launcher, unrelated untracked notes and a user-owned runtime cvtpdf.sh sentinel. The installed native serve alias/manual cut/manifest-selected converter produced a real prt1403 PDF; live-service rebuild was refused before client replacement, leaving the service usable. This was sandbox `/tmp` on `/dev/vdb` ext4, not alpha deployment/live-print acceptance. Strict+UBSan suites, mount14 and actual synthetic six-page PDF pipeline passed. No simulator, attachment, media or existing user/archive/report was changed.

## 0.3.0-native-service — December 16, 2026

- `lprip serve` owns the C `lpnative`0.2 backend for an explicitly selected regular LP01 source/start policy. Two public control endpoints proxy to independent collector/adapter backends, avoiding a collector/adapter fence deadlock. No standalone follower is needed in managed mode; other host channels remain independent.
- Read native source/from/start-quiet ENV in serve; require explicit beginning/end, and additional quiet assertion for end. No default import/replay/reattachment. Add same-UID peer validation and whole-reply size handling in the main client.
- Route CLI/ncurses finish, named RIP and ABORT CLOSE through the native tail flush/byte fence. Refuse unconfirmed public dispositions. TUI asks for QUIET; coordinated HOLD pauses native consumption, RESUME continues without rewind. Expose native status/pending fields and propagate faults. Public native STOP cannot detach a server-owned backend; orderly server stop retains pending state without sealing and stops adapter before collectors. No automatic child restart/recovery.
- Add a separate guarded `cvtpdf` launcher and corrected sealed-report shell helper: argument/FI/F/date/path/viewer handling, UTC date defaults, READY/wire requirements, private staging and no-replace publication. Preserve the existing prt1403 filter/options/appearance and all preexisting PDFs. No auto-render hook or guest EOJ inference.
- Installer rebuild refuses active or unexplained endpoints/held host locks; it never stops a process, unlinks a stale socket or overwrites existing config/launchers/runtime script. Add managed fixture socket-length preflight for alpha's approved TMPDIR. Do not start host processes during a build; this is not an atomic update/restart mechanism.
- Strict/UBSan: baseline30+4+4, native17 fixtures/90 split placements+2 bound/sink checks+9 standalone integrations,16 managed checks including2 ncurses PTY workflows;11 shell converter orchestration tests. Mount14 and unchanged renderer13+10 separately pass. No alpha managed deployment, simulator/LPDSR change, collision/crash/replay/reconciliation or performance acceptance is implied. Driver work remains deferred pending catalog recovery. See MANAGED.md and project report18.

- Additional deployment validation: two disposable guarded installer/rebuild passes preserve config, all existing launchers, unrelated untracked work and a dummy user runtime cvtpdf.sh. A live fixture rebuild is refused before client replacement; guarded serve→native cut→cvtpdf→real prt1403 PDF passes. Separate unwrapped real-renderer pipeline:52 native→54 derived bytes,4 PDF pages. Sandbox /tmp on /dev/vdb ext4 only; no alpha operation.

## 0.2.0-operator — December 15, 2026

- Add separate C `lpnative` 0.1.0 regular-file sidecar: read-only existing source, exact native archive/prefix hashes, bounded CR/LF/FF normalization, v1 intent journal, status/stop and byte-fenced `finish --quiet` host snapshots. No native EOF/FF job inference, source writes, guest/attachment change, automatic reconnect/replay or recovery. Add guarded launcher/incremental update from 99ed379; strict/UBSan: 17 normalization fixtures at 90 split placements + two bound/sink checks and nine real-service synthetic-source integrations pass, alongside original30+4+4. See deployment/NATIVE.md for append-only/exclusive-producer/operator constraints and live-acceptance limits.

- Correct deployment filesystem placement after alpha's unchanged-binary tmpfs comparison passed all 38 core checks: use the approved private tmspool/spoolripper runtime and .test-tmp, not synchronous coSci. Add an actual kernel-FD mount guard (expected mount/source/type, writable/non-sync policy, private owned directory), guarded launcher, 14 deployment checks and local-bundle fast-forward updater. No C/parser/test timeout change, state migration, old-root removal, remount or existing LP01 modification.

- Add a local Git-bundle restoration/build helper and deployment guide for the selected persistent workspace and separate projectPurge tree; no runtime behavior change, source reset, automatic purge, SIM990 configuration or service autostart.

- Add explicit host-side `ABORT CLOSE [reason]`: retain the unresolved wire range and unverified decoded prefix in an ABORTED action, with hashes, owner UID, time and fault context; advance the closed checkpoint without erasing the journal.
- Keep an unresolved startup tail quarantined but inquiry-capable instead of terminating the worker. No automatic journal replay or reconciliation is introduced; startup-tail/crash behavior remains outside the harnesses' tested scope.
- Persist HOLD after abort. Require explicit RESUME with no unresolved/queued input; bounded abort draining retains old queued bytes without pretending they start a new job.
- Add paginated LIST and job/current-state INQUIRE, plus FINISH/COMPLETE aliases for normal complete-record RIP. Published snapshots are SEALED host captures, not guest application-success claims.
- Add ncurses abort confirmation, resume, history and inquiry controls; a live pseudoterminal smoke check passed and confirmed that UI exit leaves the service running.
- Add four separate direct live-operator command checks. Strict/UBSan: 30 parser cases + four existing separation tests + four operator checks pass. No collision scenario, crash injection, restart-tail fixture, interrupted-action or automatic-reconciliation test is included.
- Preserve SIM990, native LPDSR, alpha and guest media. The separate upstream prt1403 contribution is unchanged.

## 0.1.0-offline — December 15, 2026

- Add independent C11 streaming parser and per-printer FIFO collectors.
- Select and document a variable-length LF-delimited envelope for the author's six-FF/VT control-column semantics; this envelope is an implementation choice pending native integration review.
- Add automatic marker cuts, raw journals, decoded bodies, SHA-256 manifests, header/trailer print views, environment templates, CLI RIP and ncurses controls.
- Add 30 C parser cases and four real-process multi-LP separation tests.
- Keep filename-collision handling and crash recovery assumed and outside the separation harness. Automatic crash reconciliation is not implemented; ambiguous retained tails cause a fail-closed startup refusal.
- No SIM990/LPDSR patch, guest/configuration modification, alpha operation, upstream renderer code/font import or native acceptance.

Project direction/author: Frederico Carlos Wilhelms. Assistance: Academia Co-scientist / Academia.edu, GPT-6.1 Sol, remote headless Linux. See README for Dave Pitts/TI, Filip Pynckels, Matthew R. Wilson, Ralph Benzinger and historical-source credits. Source commits include the checks actually run; build outputs and test logs are not retained in the repository.
