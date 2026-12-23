# Technical & Bibliographic References

## TI-990 & DX10 Documentation
1. Texas Instruments Incorporated. *DX10 Operating System Reference Manual* (SCI procedures `PF`, `SOS`, `LTS`, `MDS`, `AS`, `XB`; Output Queue Manager `OQ$MGR` / `OQ$COPY`; Line Printer DSR `LPDSR` and `LPD` PDT extension).
2. Texas Instruments Incorporated. (1983, December 1). *TI BASIC Reference Manual*, part 2308769-9701, Change A. (Note: DX BASIC 3.1 (1980) precedes `ON ERROR`.)
3. Texas Instruments Incorporated. (1980, March 24). *990 COBOL II: Developing the 990 COBOL User Environment* (COBOL release 3.2 / DX10 3.3).
4. Texas Instruments Incorporated. (1985, March). *DX10 COBOL Programmer's Guide*, part 2270521-9701, revision C (sequential even-length records, `ASSIGN TO OUTPUT` vs `PRINT` carriage-control behavior).

## Simulator & Rendering Ecosystem
5. **David G. Pitts.** `sim990` — TI-990 Computer Simulator (MIT License). See [third_party/licensing-reference/sim990-3.6.0-MIT-reference.txt](third_party/licensing-reference/sim990-3.6.0-MIT-reference.txt).
6. **Robert M. Supnik.** SIMH Computer History Simulation Project (`sim_console.c`, v3.3-2). See [third_party/licensing-reference/SIMH-3.3-2-console-license-reference.txt](third_party/licensing-reference/SIMH-3.3-2-console-license-reference.txt).
7. **Roger Bowler, Jan Jaeger, Jay Maynard.** Hercules System/370, ESA/390, and z/Architecture Emulator (QPL-1.0). See [third_party/licensing-reference/Hercules-3.00-COPYRIGHT.txt](third_party/licensing-reference/Hercules-3.00-COPYRIGHT.txt) and [QPL-1.0-Hercules.txt](third_party/licensing-reference/QPL-1.0-Hercules.txt).
8. **Filip Pynckels.** `prt1403` — Print a text file to PDF in IBM 1403 retro style (GPLv3): <https://github.com/Pynckels/prt1403> (examples: <https://github.com/Pynckels/prt1403/tree/main/tests/testOut>; contributors: [Harry6598](https://github.com/Harry6598), [JoeMcMahon](https://github.com/joemcmahon), [LeslieMurphy](https://github.com/LeslieMurphy)).
9. **Matthew R. Wilson (racingmars).** `virtual1403` — Virtual IBM 1403 line printer: <https://github.com/racingmars/virtual1403>
10. **IBM 1403 Chain-Printer Fonts (`IBM140310Pitch-Regular-MRW`):** <https://ibm-1401.info/1403Fonts.html#Fonts>
11. **IBM Plex Mono (`IBMPlexMono-Regular`):** SIL Open Font License ([third_party/licensing-reference/IBMPlexMono-Regular.license](third_party/licensing-reference/IBMPlexMono-Regular.license)).
12. **SDL Hercules Hyperion** (1403 pipeline/sockdev reference): <https://github.com/SDL-Hercules-390/hyperion>
13. **Nakazoto.** `1DLIFE.BAS` (radius-2 B23/S24 1D Life), CenturionComputer repository: <https://github.com/Nakazoto/CenturionComputer>

## Companion TI-990 / `sim990` Driver Project
11. **Frederico Carlos Wilhelms.** `CpuBoard` / `myTI990` (TMS99000 / RP2040 emulator & `sim990` host integration): <https://github.com/fredcwbr/CpuBoard>
    - Guest `LP01` end-of-print handling driver modification (`LP01 driver end-of-print handling/native-eoj`): `TMS99000/software/ti990_os/sim990/lp01-native-eoj/` (`D300C` LPDSR overlay + `OQ$COPY` worker extension for `lp01-framed-eoj/1`).
    - `sim990` opt-in unbuffered `LP01` parallel adapter & TI911 CRU `TB` fix: `TMS99000/software/ti990_os/sim990/`.

## Project Deployment & Protocol Guides
11. [MANUAL.md](MANUAL.md) — `lprip` CLI, TUI, and `lp01-framed-eoj/1` specification.
12. [deployment/PLAIN.md](deployment/PLAIN.md) — Passive plain-LP01 mode and operator cuts.
13. [deployment/MANAGED.md](deployment/MANAGED.md) — Managed `serve` lifecycle and legacy normalized mode.
14. [deployment/HISTORY.md](deployment/HISTORY.md) — UTC-date-grouped history API and TUI navigation.
15. [deployment/NATIVE.md](deployment/NATIVE.md) — Standalone legacy `lpnative` reference.
