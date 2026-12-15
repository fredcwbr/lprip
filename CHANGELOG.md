# Changelog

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
