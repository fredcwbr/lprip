# lprip User & Developer Manual

## 1. Architecture

`lprip` separates host spool collection from simulator execution:

```text
sim990 (DX10 guest) ──► lp01.out (regular file on non-sync mount)
                            │ (read-only tail, O_NOATIME)
                            ▼
                       lpnative (managed by `lprip serve`)
                            │ (v1 framed records + explicit EOJ cut fence)
                            ▼
                  lprip worker (one process per printer)
                            │
                            ├──► <root>/.spool/<LP>/journal.bin  (raw wire archive)
                            └──► <root>/reports/<LP>/YYYYMMDD/lp-<LP>-NNNNNN-<id>.{txt,txt.body,txt.wire,txt.json,txt.READY}
                                                                      │
                                                                      ▼ (optional)
                                                           deployment/cvtpdf.sh
                                                         (sim990_1403_filter + prt1403)
```

- **Isolation:** `lpnative` never writes to `lp01.out` and never modifies guest media.
- **Filesystem safety:** `lprip` requires a private runtime root (`chmod 0700`, owned by the current user) on a non-`sync` filesystem (`deployment/runtime_guard.py` enforces mount policy).
- **Socket path limit:** Linux `AF_UNIX` paths must fit in 107 bytes (`<abs-root>/.run/<LP>.sock`); keep `--root` short.

---

## 2. Building & Testing

```sh
# Standard build (outputs to ./build/{lprip,lpnative})
make

# Build to an external directory
make BUILD=/tmp/lprip-build

# Run full C + Python test suites
make test test-operator test-native test-managed test-plain test-history test-pdf-helper
python3 tests/framed_eoj.py ./build/lprip ./build/lpnative

# Optional strict UBSan verification
make clean
make CFLAGS="-D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -Isrc -O1 -g -std=c11 -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fno-sanitize-recover=all" all test
python3 tests/framed_eoj.py ./build/lprip ./build/lpnative
```

---

## 3. CLI Reference

All commands accept `--root <dir>` (or `LPRIP_ROOT`) and `--printer <NAME>` (e.g., `LP01`).

| Command | Description |
|---|---|
| `lprip serve --root <dir> --printers LP01[,LP02] [native opts]` | Run foreground supervisor, per-printer workers, and optional managed `lpnative` sidecar. |
| `lprip status --root <dir> --printer LP01` | Print JSON status for the printer and managed native sidecar (`wire_protocol`, byte offsets, `unresolved_wire_bytes`, `reports_this_session`, `held`, `fault`). |
| `lprip rip --root <dir> --printer LP01 [name_tpl] [rel_dir]` | Seal already-parsed complete records into a report (`-` uses default filename while overriding directory). |
| `lprip finish --root <dir> --printer LP01 [--quiet]` | Alias for `rip`; `--quiet` requests a native tail-flush fence before sealing. |
| `lprip complete --root <dir> --printer LP01 [--quiet]` | Alias for `finish`. |
| `lprip ABORT CLOSE --root <dir> --printer LP01 '<reason>'` | Quarantine unresolved bytes, record an `ABORTED` action, and place the virtual printer in `HOLD`. |
| `lprip resume --root <dir> --printer LP01` | Release `HOLD` after the operator verifies a clean boundary. |
| `lprip list --root <dir> --printer LP01 [after_token]` | Paginated job list (32 entries, lexical token order). |
| `lprip history --root <dir> --printer LP01 ...` | UTC-date-grouped job history (dates DESC, within-date DESC by default). |
| `lprip inquire --root <dir> --printer LP01 [job_token]` | Inspect current printer state or a specific `report-*` / `abort-*` manifest. |
| `lprip tui --root <dir> --printers LP01[,LP02]` | Launch the independent `ncurses` operator console. |

### Managed Native Source Options (`lprip serve`)
- `--native-source <path>` (or `LPRIP_LP01_NATIVE_SOURCE`): path to `sim990`'s regular `lp01.out` file.
- `--native-from beginning|end` (or `LPRIP_LP01_NATIVE_FROM`): starting offset policy.
- `--native-mode plain|normalized|framed-eoj` (or `LPRIP_LP01_NATIVE_MODE`):
  - `plain` *(default)*: passive capture, operator cuts only.
  - `normalized`: legacy CR/FF normalization, operator cuts only.
  - `framed-eoj`: Option A (`lp01-framed-eoj/1`), automatic publication on `EOJ + CLOSE`.

---

## 4. ncurses TUI Keybindings (`lprip tui`)

| Key | Action |
|---|---|
| `j` / `k` | Select printer or scroll inquiry/history view |
| `r` | Manual `RIP` / `FINISH` using default template |
| `n` | Manual `RIP` with custom filename template and relative directory |
| `a` | `ABORT CLOSE` (prompts for confirmation and reason; places printer in `HOLD`) |
| `u` | `RESUME` a held printer |
| `h` | Open UTC-date-grouped History (`d` reverses dates, `t` reverses within-date order, `n` next 32, `b` first page, `r` refresh) |
| `i` | Inquire current printer / selected job manifest |
| `q` | Exit TUI (does **not** stop `lprip serve`) |

---

## 5. Wire Protocols

### 5.1 Internal v1 Record Envelope (`lprip` worker FIFO)
```text
normal record : 0x20 <payload bytes other than LF> 0x0A
new-page line : 0x0B <payload bytes other than LF> 0x0A
report end    : 0x0C 0x0C 0x0C 0x0C 0x0C 0x0C 0x0A
```

### 5.2 Option A Native Framing (`lp01-framed-eoj/1`, `--native-mode framed-eoj`)
7-bit clean, DLE (`0x10`) byte-stuffed transport emitted by an instrumented DX10 `LPDSR` (`D300C`) + `OQ$COPY` worker:

| DX10 Operation | Wire Sequence | Host Action |
|---|---|---|
| `OPEN >00` | `10 4F 0D 0D` (`DLE 'O'` + preserved `CR CR`) | Records lifecycle `OPEN` (not prepended to report body). |
| `Write ASCII >0B` / `Write Binary >0C` | Ordinary `DATA` with every `0x10` doubled (`10 10`) | Unescaped to `DATA`. Single DX10 `CR+FF` / leading `FF` maps to `VT` (`0x0B`) page break; multi-`FF` runs (e.g. literal `6×FF`) stay verbatim `DATA` and **never** trigger a cut. Leading `CR` (`0x0D`) at column 1 is folded for uniform alignment. |
| `Write EOF >0D` | `10 45` (`DLE 'E'`) | Marks report end-pending (`eoj_pending = 1`); does **not** publish yet. |
| `CLOSE >01` | `10 43 0D 0D 10 5A` (`DLE 'C'` + preserved `CR CR` + `DLE 'Z'`) | Completes transport envelope. If `eoj_pending == 1`, flushes any partial line and **automatically seals & publishes** the report. `CLOSE` without `EOJ` does **not** cut. |

> **Completion claim separation:** Sealing on `EOJ + CLOSE` proves the transport envelope completed cleanly; it does **not** assert supervisor CLOSE return status, guest application exit code (`application_exit: null`), or physical device drain.

---

## 6. Rendering Sealed Reports to IBM 1403 PDF

`deployment/cvtpdf.sh` invokes **`$TOOLS/sim990_1403_filter`** and **`$TOOLS/prt1403`** directly from the `TOOLS` directory (it does **not** fall back to bare `PATH`; default `TOOLS=/home/fred/co-scientist-outputs/spoolripper/bin`).

### Tested Standalone Checkout, Build & Render Recipe
1. Build `sim990_1403_filter` from the bundled source in [contrib/sim990_1403_filter/](contrib/sim990_1403_filter/) (originated from local `prt1403` contribution commit `25e6272`):
   ```sh
   mkdir -p /tmp/lprip-tools
   cc -O2 -std=c11 -Wall -Wextra -Wpedantic -Werror \
     contrib/sim990_1403_filter/sim990_1403_filter.c \
     -o /tmp/lprip-tools/sim990_1403_filter
   ```
2. Install upstream **`prt1403`** (Filip Pynckels, GPLv3, <https://github.com/Pynckels/prt1403>) into the same `TOOLS` directory:
   ```sh
   git clone https://github.com/Pynckels/prt1403.git /tmp/prt1403
   pip install -r /tmp/prt1403/requirements.txt
   cp /tmp/prt1403/prt1403 /tmp/lprip-tools/prt1403
   chmod +x /tmp/lprip-tools/prt1403
   ```
   *(Note: upstream `prt1403` supports `-e`; `--report-trailers` is an optional local enhancement from contribution `09c4a2d`/`25e6272`.)*
3. Render a sealed `.wire` report:
   ```sh
   EVC=0 TOOLS=/tmp/lprip-tools \
     bash deployment/cvtpdf.sh /path/to/reports/LP01/20261223/lp-LP01-000001-xxxxxx.txt
   ```
4. For local alpha rebuilds from a standalone checkout (without historical ZIP archives), use `deployment/install-local.sh --rebuild` or `make BUILD=/path/to/build`.

### DX10 `PF` Page-Length Alignment
- DX10's `PF` / `OQ$COPY` defaults to **61 lines/page** when `NUMBER OF LINES/PAGE` is left blank or `0`.
- `prt1403` defaults to **59 lines/page** with headers enabled, or **61 lines/page** with `-n` (`--noheader`).
- To suppress DX10's 61-line auto-eject on continuous reports (e.g., 120 continuous lines or 500-line `LIFE133` tables), set `PF` prompt **`NUMBER OF LINES/PAGE = 999`**. To match `prt1403`'s default with headers, set **`NUMBER OF LINES/PAGE = 59`**.
