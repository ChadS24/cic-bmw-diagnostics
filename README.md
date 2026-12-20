# BMW Diagnostics

Native BMW HMI plugin for the CIC (E and F series): scans the ECUs, lists their fault memories and
clears them, like a handheld tester. It is a CFW `native` module using the original iDrive list
(no LVGL, no renderer, no extra process). Spanish and English follow the CIC language.

**Status 0.1.0: host tests and SH4 build only. Nothing has run in the car yet.**

| Area | State |
|---|---|
| Catalog from the EDIABAS PRG files (E and F series, 802 ECU rows, 566 fault tables) | Generated, committed in `catalog/`. Fault texts are German |
| KWP ident (`1A 80`), fault read (`18 02 FF FF`), clear (`14 FF 00`) | Same as the DDE reads proven in the car (ident only); fault read/clear **not yet in the car** |
| UDS ident (`22 F1 50`), fault read (`19 02 FF`), clear (`14 FF FF FF`) | Checked against EdiabasLib (`IDENT_FUNKTIONAL` of F01). **Never tried on a real F-series ECU** |
| Page model, worker, confirmation before clearing, report files | Host tests with a fake car pass |
| SH4 build and ZIP | Builds. Not installed anywhere |
| Extended fault data on a fault (frequency, km, LZ counter, environment values) | KWP only, and only for the 171 SGBDs whose decoding matched the EdiabasLib oracle (includes the N57 DDE). Other units say "format not verified". UDS pending. **Not read in the car yet** |
| Spanish/English fault texts | **Not implemented** (German from the PRG) |

## Use

Open **Vehicle information > BMW Diagnostics** (needs CFW 0.8.8, `REMOTE_HMI` active).

1. **Start full diagnosis** probes every known address (about 200, roughly 1 minute), identifies each
   ECU that answers against the catalog and reads its faults.
2. Pick a unit to see its faults (code and Present/Stored, `MIL` if the lamp is on). Press a fault for the
   detail page: description, status and, on press, the extended read (frequency, mileage, LZ counter and the
   environment values).
3. **Clear faults of this unit** or **Clear all faults** show a confirmation page first (it starts on
   *Cancel*). The previous report is written to `before-clear.txt` in the plugin data directory, the
   clear request is sent, then the faults are read again to verify.

Clearing is per ECU: KWP and UDS clear a whole fault memory, not one code. Park the car with the ignition on.

## Layout

| Path | What |
|---|---|
| `src/app.c` | page model (rows/select), worker thread, scan/read/clear |
| `src/proto.c` | ident and fault parsers, requests |
| `src/catalog.c` | loads `catalog/ecus.tsv`, looks up fault texts |
| `src/module.c`, `src/transport_moip.c` | CFW module adapter and MOIP transport (tester F7) |
| `third_party/cfw-diag/` | verbatim copy of CFW `diag.h`, `module.h`, `moip.c` (see `SOURCE.txt`) |
| `tools/bmw_catalog.py`, `tools/prg.py` | catalog generator (needs the PRG files, host only) |
| `tools/bmw_detail.py`, `tools/detail_probe.py` | learn the extended-data layout per SGBD and verify it against the oracle; writes `catalog/detail/` |
| `tools/build.py`, `tools/run_host_tests.py` | SH4 build and package, host tests |
| `private/` | EdiabasLib oracle and PRG files, **never committed** |

Rules: PRG files, keys and personal data never go to Git; the catalog (derived text) always does.
A passing build or host test is not evidence of behaviour in the car.
