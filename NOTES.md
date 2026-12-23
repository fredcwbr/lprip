# Engineering & DX10 Integration Notes

## Companion Modified Driver (`sim990` / TI-990 RP2040 Project)

The guest-side `LP01` end-of-print driver modification (`LP01 driver end-of-print handling/native-eoj`) is maintained in the companion **TI-990 / RP2040 (`CpuBoard` / `TMS99000`)** repository (<https://github.com/fredcwbr/CpuBoard>) at:

- `TMS99000/software/ti990_os/sim990/lp01-native-eoj/` (`option_a.py`, `patch.py`, `harness.py`, `test_eoj.py`, `test_option_a.py`, `verify_xas.py`, and `review/` assembly/patch artifacts)

`lprip --native-mode plain` (the default) works with unmodified `sim990` / DX10 `LP01`. Enabling `--native-mode framed-eoj` consumes the `lp01-framed-eoj/1` stream emitted when that modified `D300C` + `OQ$COPY` driver is enabled on the guest.

## 1. Option A (`lp01-framed-eoj/1`) Live DX10 Findings

During end-to-end validation on a real TI-990/10A DX10 3.7.0 (`D300` / `D300C`) guest under `sim990`, the following hardware/OS behaviors were established:

1. **BS SEQ EOF path (`>0030` at `>0B04`):** Live DX10 `Read ASCII >09` on a blank-compressed sequential disk file signals EOF via error code `>0030` in `@>0001(R1)` and takes alternate return `>0B04` (setting `>2000` in `@>0004(R9)`). The `OQ$COPY` worker hook handles both `>0B04` (`R0 == >0030`) and device EOF, rejecting `>1700` and nonzero input errors.
2. **Dynamic output LUNO (`>FFFE` wildcard):** `OQ$MGR` allocates output LUNOs dynamically via Assign LUNO SVC (`XOP @>1DB2, 15`). Gating on `D300C`'s exact physical printer control block (`CB == >09F6`) ensures only `LP01` traffic is framed while leaving all other devices untouched.
3. **`LP01` (`LPD`) vs `PF` / `OQ$COPY` pagination:** Inspection of `SYS300.S$SYSGEN.SYSTEM.TABLES.LPD` confirmed that `LPDSR` itself has no device-level pagination counter; auto-pagination at 61 lines/page is performed by `PF` / `OQ$COPY` via `PF`'s 5th parameter (`NUMBER OF LINES/PAGE = *INT`). Setting `NUMBER OF LINES/PAGE = 999` disables DX10's 61-line auto-eject cleanly.
4. **DX10 `CR+FF+CR` page breaks & column-1 alignment:** With `PF ANSI FORMAT = YES`, DX10 emits `\r\x0c\r` (CR + FF + CR, without LF) for ASA `'1'` form feeds, and prefixes normal lines with `\r`. In `src/native.c` (`framed-eoj` mode):
   - Single `FF` (`0x0C`) after `CR` or at start-of-line maps to v1 `VT` (`0x0B`), while multi-`FF` runs (e.g. literal `6×FF`) are preserved verbatim as `DATA`.
   - Leading `CR` (`0x0D`) at `length == 0` is folded so both normal lines and post-form-feed lines align identically at column 1.
5. **Non-`PF` `LP01` callers (`TINFO` / `LTS`):** Live 4-terminal testing confirmed `LTS` → `LP01` submits through `OQ$COPY` and auto-seals cleanly under `lp01-framed-eoj/1`.

---

## 2. Live 4-Terminal Concurrent Stress Test Summary

All 4 VDT911 terminals (`ST01`–`ST04`) were launched concurrently via `threading.Barrier(4)` against live `lprip serve --native-mode framed-eoj`:

- **`ST01`:** DX BASIC 3.1 210-line Lorem Ipsum (`BASLOR`, `ANSI=YES, NOLINES=999`) + 500×133 `LIFE133` BASIC output (`NOLINES=999`).
- **`ST02`:** DX10 COBOL 3.2.1 compilation reports (`CBLLORLS` & `LIFECLST`, both `0 ERRORS, 0 WARNINGS`) + 210-line COBOL Lorem Ipsum (`CL3`, `ANSI=YES, NOLINES=999`) + 500×133 `LIFE133` COBOL output (`NOLINES=999`).
- **`ST03`:** Edge-case `PF` payload (`CR CR`, literal `6×FF`, literal `DLE 'E'/'C'/'O'/'Z'`) — zero false cuts, all literal bytes preserved verbatim.
- **`ST04`:** `TINFO` (`LTS` → `LP01`) — auto-sealed cleanly.
- **Result:** `175,329` bytes raw `lp01.out`, `176,630` bytes wire (`captured == parsed == published == closed_through`), `unresolved_wire_bytes = 0`, `aborts = 0`, `cvtpdf_rc = 0` on every PDF. Native BASIC and COBOL 500×133 `LIFE133` outputs matched each other byte-for-byte and matched the independent reference (`SHA-256 = 32fa9cf2439e98dc378b8b241008fd5f27b828b3b6417e9c724830ac911e5f7b`).

---

## 3. Known Limitations & Non-Goals

- **No crash auto-reconciliation:** Unresolved startup tails enter `FAULT` / `HOLD` for explicit operator disposition (`ABORT CLOSE` + `RESUME`).
- **Regular-file mount policy:** Runtime roots and `lp01.out` must reside on a non-`sync` mount; synchronous mounts (`-o sync`/`dirsync`) are rejected by `deployment/runtime_guard.py`.
- **Single producer per FIFO:** Each `<root>/.run/<LP>.fifo` supports one producer (`lpnative` in managed mode).
