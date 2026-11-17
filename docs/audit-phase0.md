# Phase 0 audit record

Standard audit S1 to S10 and phase audit A0, run on 17 November 2026 on an Apple M4 Pro under macOS 27.2 with Xcode 27.

| Id | Result | Evidence |
| --- | --- | --- |
| S1 | Pass | Debug and Release builds: 0 errors, 0 warnings |
| S2 | Pass | `scripts/run-tests.sh --analyze`: 0 findings |
| S3 | Pass | `scripts/run-tests.sh --sanitize`: 44 of 44 tests pass under ASan and UBSan |
| S4 | Pass | `scripts/audit.sh`: no pointer-to-integer casts, no `long` in `engine/formats`. Every on-disk read goes through the bounds-checked byte reader |
| S5 | Pass | `scripts/fuzz.sh 600`, 10 minutes per reader: pk3 792,576 inputs, bsp 16,923,136, ftx 17,016,064, sav 16,532,480, spv 17,291,264, ssv 17,277,952; no sanitizer reports |
| S6 | Pass | `scripts/audit.sh`: SPDX header on every new file, `COPYING` and `game/LICENSE-ritual.md` present, no retail data in the tree or in `git ls-files` |
| S7 | Pass | `scripts/vendor-hash.sh --check`: all three `vendor/` copies match `docs/UPSTREAM.md`. No openmohaa or Ritual file has been forked yet |
| S8 | Pass | `scripts/audit.sh`: no untracked TODO, no inline assembly or Win32 constructs |
| S9 | Pass | `engine/formats`: 44 of 44 functions tested, 86% of lines. App shell covered by the UI test T0.8 |
| S10 | Pass | Design doc checklists ticked; five deviations added to the decision log, including the switch to the retail save oracle |
| A0.1 | Pass | `scripts/audit.sh`: regenerating the project from `project.yml` leaves no diff |
| A0.2 | Pass | `scripts/audit.sh`: all warning, architecture, deployment and floating-point flags present |
| A0.3 | Pass | `RetailDataDirectory()` reads only `FAKK2_DATA_DIR` or the sibling folder; a clean clone skips the 8 retail-data tests |
| A0.4 | Pass | `scripts/audit.sh`: `git ls-files` holds no retail data or Windows binaries |

No blockers or majors were found.
