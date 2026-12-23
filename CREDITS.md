# Credits, Acknowledgments, and Licensing

`lprip` is licensed under the **GNU General Public License v3.0 (GPLv3)** — see [LICENSE](LICENSE).

This project exists because of decades of foundational work by simulator authors, retro-computing preservationists, and open-source contributors. Special thanks and explicit legal/licensing acknowledgments are recorded below.

---

## Project Author & Assistance

- **Frederico Carlos Wilhelms** — project author, architecture direction, TI-990/DX10 integration, hardware/host validation, and acceptance testing.
- **AI Research & Implementation Assistance:**
  - **Academia Co-scientist / Academia.edu** (GPT-6.1 Sol) — protocol design, C11 collector/sidecar implementation, test harnesses, and technical documentation.
  - **Antigravity (Google DeepMind)** — Option A (`lp01-framed-eoj/1`) guest/host integration, live DX10 verification, `CR+FF` pagination & column-1 alignment fixes, and repository packaging.

---

## Special Credits & Upstream Legal Notices

### 1. David G. Pitts — `sim990` (TI-990 Simulator)
Special thanks to **David G. Pitts** for creating and maintaining **`sim990`**, the TI-990 minicomputer simulator that makes running and preserving Texas Instruments DX10 software possible on modern systems.

- **Copyright:** Copyright (c) 2024 David G. Pitts (original `sim990` development since 2003; homepage: <https://www.cozx.com/dpitts/ti990.html>)
- **License:** MIT License
- **Reference notice:** [third_party/licensing-reference/sim990-3.6.0-MIT-reference.txt](third_party/licensing-reference/sim990-3.6.0-MIT-reference.txt)
- **Additional `sim990` / TI-990 ecosystem credits:** **Peter Kuschnerus** (2000–2003, `ibmfloat.c` adapted from Hercules) and **Ralph Benzinger** (`xdt99` / `xas99` / `xda99` TMS9900 cross-assembler/disassembler used to verify the companion `lp01-native-eoj` driver extensions).

### 2. Robert M. Supnik & the SIMH Project
Special thanks to **Robert M. Supnik** and the **SIMH** (Computer History Simulation Project) community, whose simulator console I/O library (`sim_console.c`) and emulation patterns influenced `sim990` and the broader minicomputer preservation ecosystem.

- **Copyright:** Copyright (c) 1993–2004, Robert M. Supnik
- **License:** MIT-style permissive license with no-endorsement clause (*"Except as contained in this notice, the name of Robert M. Supnik shall not be used in advertising or otherwise to promote the sale, use or other dealings in this Software without prior written authorization from Robert M. Supnik."*)
- **Reference notice:** [third_party/licensing-reference/SIMH-3.3-2-console-license-reference.txt](third_party/licensing-reference/SIMH-3.3-2-console-license-reference.txt)

### 3. Roger Bowler, Jan Jaeger, Jay Maynard & the Hercules Project
Special thanks to **Roger Bowler**, **Jan Jaeger**, **Jay Maynard**, and the **Hercules** mainframe emulator contributors, whose `ibmfloat` and mainframe-spooling heritage (`hercules_1403_pipe`, `hercules_1403_sockdev`) appear in the `sim990` and `prt1403` ecosystems.

- **Copyright:** Copyrighted by Roger Bowler and others (initial developers: Roger Bowler, Jan Jaeger, Jay Maynard)
- **License:** Q Public License Version 1.0 (QPL-1.0)
- **Reference notices:**
  - [third_party/licensing-reference/Hercules-3.00-COPYRIGHT.txt](third_party/licensing-reference/Hercules-3.00-COPYRIGHT.txt)
  - [third_party/licensing-reference/QPL-1.0-Hercules.txt](third_party/licensing-reference/QPL-1.0-Hercules.txt)

### 4. Filip Pynckels — `prt1403` & IBM 1403 Rendering Heritage
Special thanks to **Filip Pynckels** for creating **`prt1403`** (<https://github.com/Pynckels/prt1403>, GPLv3), the retro IBM 1403 line-printer PDF renderer used alongside `lprip`'s `deployment/cvtpdf.sh` helper and `sim990_1403_filter` to render sealed DX10 listings into authentic greenbar PDFs.

- **Copyright:** Copyright (c) 2025 Filip Pynckels (`prt1403`, GNU General Public License v3.0 or later)
- **Repository:** <https://github.com/Pynckels/prt1403>
- **Examples & test gallery:** <https://github.com/Pynckels/prt1403/tree/main/tests/testOut>
- **`prt1403` Contributors:**
  - **[Harry6598](https://github.com/Harry6598)** (Windows testing & documentation)
  - **[JoeMcMahon](https://github.com/joemcmahon)** (`--lpi` 6/8 LPI support)
  - **[LeslieMurphy](https://github.com/LeslieMurphy)** (`--asaCarriageControl` and `--datefmt`)
- **IBM 1403 & Font Heritage:**
  - **`virtual1403`** by **Matthew R. Wilson (racingmars)**: <https://github.com/racingmars/virtual1403> (design inspiration and 1403 rendering logic)
  - **IBM 1403 Chain-Printer Font (`IBM140310Pitch-Regular-MRW.ttf`):** <https://ibm-1401.info/1403Fonts.html#Fonts>
  - **IBM Plex Mono (`IBMPlexMono-Regular.ttf`):** SIL Open Font License — see [third_party/licensing-reference/IBMPlexMono-Regular.license](third_party/licensing-reference/IBMPlexMono-Regular.license)
  - **SDL Hercules Hyperion** (mainframe 1403 spooling integration): <https://github.com/SDL-Hercules-390/hyperion>

### 5. Texas Instruments (TI-990 / DX10 Historical Platform)
- **Texas Instruments Incorporated** retains all rights to the TI-990 hardware architecture, DX10 operating system, DX BASIC 3.1, and DX10 COBOL 3.2.1.
- **No proprietary TI binaries, ROM images, or DX10 disk images are distributed in this repository.** All code in `lprip` is an independent clean-room host utility written in C11 and POSIX shell/Python test scripts.

### 6. Nakazoto — 1D Cellular Automaton Verification Benchmark
- **Nakazoto** (`CenturionComputer` / `1DLIFE.BAS`, radius-2 B23/S24 rule) — inspiration for the independent 500×133 BASIC/COBOL native verification workload used during `lprip` end-to-end stress testing.

### 7. System Libraries
- **OpenSSL (`libcrypto`)** — SHA-256 content hashing for report manifests and raw wire integrity.
- **ncurses (`libncurses`)** — independent terminal operator UI (`lprip tui`).
