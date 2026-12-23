# lprip — Multi-LP Spooler & Framed-EOJ Report Ripper for TI-990 / SIM990

**License:** GNU General Public License v3.0 ([LICENSE](LICENSE))  
**Author & Direction:** Frederico Carlos Wilhelms  
**Credits & Upstream Legal Notices:** See [CREDITS.md](CREDITS.md) (special thanks to **David G. Pitts** / `sim990`, **Robert M. Supnik** / `SIMH`, **Roger Bowler, Jan Jaeger, Jay Maynard** / `Hercules`, and **Filip Pynckels** / `prt1403`).

---

## Overview

`lprip` is a standalone **C11** host-side line-printer spooler, report separator, and **ncurses** operator TUI built for the **TI-990 / DX10** environment running under **Dave Pitts' `sim990`**.

It replaces fragile silence-timeout heuristics with explicit, lossless report capture, SHA-256 manifest sealing, and optional **operation-aware native framing (`lp01-framed-eoj/1`)** that automatically separates back-to-back DX10 print jobs with zero phantom blank pages and full preservation of literal control bytes (including literal `6×FF`, `CR CR`, and `DLE`).

### Key Capabilities
- **Multi-LP C11 collector (`lprip`):** one independent worker process per virtual printer (`LP01`, `LP02`, ...), private Unix-domain control sockets, raw byte journals, and atomic `.READY` report publication with SHA-256 manifests.
- **Read-only regular-file native sidecar (`lpnative`):** tails `sim990`'s regular `lp01.out` file without modifying the source file or requiring FIFOs.
- **Three explicit native modes:**
  - `--native-mode plain` *(default)*: passive plain LP01 capture with operator cuts (`rip` / `finish` / TUI `r`).
  - `--native-mode normalized`: legacy CR/FF normalization without automatic EOJ.
  - `--native-mode framed-eoj` *(opt-in Option A, `lp01-framed-eoj/1`)*: 7-bit clean DLE-escaped native framing with explicit `OPEN`, `EOJ`, and `CLOSE` envelopes, automatic report publication on `EOJ + CLOSE`, DX10 `CR+FF` pagination, uniform column-1 alignment, and lossless preservation of literal `6×FF` / `DLE` in data.
- **Independent ncurses Operator TUI (`lprip tui`):** live status, manual `RIP`/`FINISH`, `ABORT CLOSE` (HOLD) / `RESUME`, job inquiry, and UTC-date-grouped paged history.
- **IBM 1403 PDF rendering helper (`deployment/cvtpdf.sh`):** converts sealed `.wire` reports into retro IBM 1403 greenbar PDFs via `sim990_1403_filter` + [**`prt1403`**](https://github.com/Pynckels/prt1403) (Filip Pynckels, GPLv3; inspired by [**`virtual1403`**](https://github.com/racingmars/virtual1403) by Matthew R. Wilson and using [IBM 1403 chain-printer fonts](https://ibm-1401.info/1403Fonts.html#Fonts) and IBM Plex Mono).

---

### Companion Guest Driver (`sim990` / TI-990 RP2040 Project)
The `--native-mode framed-eoj` (`lp01-framed-eoj/1`) profile pairs with the modified DX10 `LP01` driver (`D300C` LPDSR overlay + `OQ$COPY` worker extension, default-off) maintained in the companion **TI-990 / RP2040 (`CpuBoard` / `TMS99000`)** project:

- **Repository:** <https://github.com/fredcwbr/CpuBoard> (`TMS99000/software/ti990_os/sim990/lp01-native-eoj/`, originated from `LP01 driver end-of-print handling/native-eoj`)
- **Simulator integration:** `TMS99000/software/ti990_os/sim990/` (Dave Pitts' `sim990` with TI911 CRU `TB` fix and opt-in unbuffered `LP01` parallel adapter)

---

## Documentation Map

| Document | Contents |
|---|---|
| [MANUAL.md](MANUAL.md) | Complete CLI, TUI, wire protocols (`v1`, `native-plain/1`, `lp01-framed-eoj/1`), configuration, and PDF rendering manual |
| [NOTES.md](NOTES.md) | Engineering & DX10 integration notes (`OQ$COPY`, `LP01` `LPD` vs `PF` pagination, `>0030` EOF, stress-test results) |
| [CREDITS.md](CREDITS.md) | Full author credits and upstream `sim990`, `SIMH`, `Hercules`, `prt1403`, and TI-990 legal/licensing notices |
| [REFERENCES.md](REFERENCES.md) | Technical & bibliographic references |
| [samples/README.md](samples/README.md) | Runnable `framed-eoj` demo script plus verified DX BASIC 3.1 and DX10 COBOL 3.2.1 sample programs |
| [deployment/](deployment/README.md) | Deployment guides (`PLAIN.md`, `MANAGED.md`, `NATIVE.md`, `HISTORY.md`), local installer, and `cvtpdf.sh` |
| [CHANGELOG.md](CHANGELOG.md) | Release and milestone history |

---

## Quick Start

### 1. Build & Test
Requirements: Linux/POSIX, C11 compiler (`gcc`/`clang`), `make`, `libncurses-dev`, `libssl-dev` (`libcrypto`), and Python 3 (for integration tests only; production daemons and TUI are pure C11).

```sh
make
make test test-operator test-native test-managed test-plain test-history test-pdf-helper
python3 tests/framed_eoj.py ./build/lprip ./build/lpnative
```

### 2. Run the Self-Contained `framed-eoj` Demo
```sh
bash samples/demo_framed_eoj.sh
```
This starts a private `lprip serve --native-mode framed-eoj` instance under `/tmp`, feeds two back-to-back `lp01-framed-eoj/1` jobs (including literal `6×FF`, literal `DLE 'E'/'C'/'O'/'Z'`, and DX10 `CR+FF` page breaks), verifies automatic report separation with `unresolved_wire_bytes = 0`, and cleans up.

### 3. Run Against a Live `sim990` `lp01.out`
```sh
# Private runtime root (mode 0700, on a non-sync filesystem)
mkdir -m 0700 -p /tmp/lprip-demo

# Start managed service in Option A framed-eoj mode (or omit --native-mode for default plain mode)
./build/lprip serve \
  --root /tmp/lprip-demo \
  --printers LP01 \
  --native-source /path/to/lp01.out \
  --native-from beginning \
  --native-mode framed-eoj

# In another terminal: inspect status or launch the ncurses TUI
./build/lprip status --root /tmp/lprip-demo --printer LP01
./build/lprip tui    --root /tmp/lprip-demo --printers LP01
```

---

## Legal & License Summary

- `lprip` source code, scripts, and documentation are licensed under the **GNU General Public License v3.0 (GPLv3)** — see [LICENSE](LICENSE).
- Upstream legal notices for `sim990` (David G. Pitts, MIT), `SIMH` (Robert M. Supnik), and `Hercules` (Roger Bowler, Jan Jaeger, Jay Maynard, QPL-1.0) are preserved verbatim in [third_party/licensing-reference/](third_party/licensing-reference/) and detailed in [CREDITS.md](CREDITS.md).
- No proprietary Texas Instruments ROMs, DX10 operating system files, or disk images are included in this repository.
