# Changelog

Versions follow `version` in `packaging/plugin.ini`.

## Unreleased - English catalog

- Fault texts, unit names and freeze-frame value names are in English. About 33,000 catalog texts were German,
  even in BMW's English PRG set; they are translated, and clearly wrong English (such as "Embassy" for message
  or "barrel" for cylinder) is corrected. German signal names in fault texts read as plain English, like BMW's own
  English entries (`Status_Bremsung_Fahrer` becomes "driver braking status"); message IDs and names that are not
  German words stay as BMW writes them.
- `tools/de_en.tsv` holds the translations; the catalog generators apply it, so a regenerated catalog stays English.

## 0.3.3 - Only real faults on F series

- UDS units: only pending and confirmed faults are read and counted. The list used to include every code the unit
  knows whose self-test had not finished, so a healthy car could show more than a thousand faults.
- UDS faults are shown as *Present*, *Stored* or *Pending*.
- When a fault list does not fit in one answer the count ends in `+` instead of looking exact.

## 0.3.2 - A diagnosis survives lost connections

- When the connection with the CIC's diagnosis service is lost, the app reconnects and repeats the read instead
  of leaving the remaining units out of the list. Clearing faults is never repeated by itself.
- Notices about an earlier session, an error from one unit or a very long fault list no longer end the diagnosis.
- Very long fault lists show the faults that fit.
- The plugin log records why each request or connection failed.

## 0.3.1 - Automatic diagnosis route

- The app finds by itself the diagnosis tester that reaches the car's units: F7, FA, F4 and then the other
  instances offered by the CIC. Cars that do not offer F7 no longer stop at *Diagnosis service unavailable*.
- *No unit answered* shows the diagnosis instances the CIC offers. The plugin log records them with the result
  per tester.
- *Diagnosis service unavailable* shows a code: E1 connection failed, E2 network off, E3 service not ready.
  The plugin log records the cause.

## 0.3.0 - Clearer menus

- Unit list: units with faults first (most faults on top), then unreadable, then clean units.
- Unit list: summary *N units · M faults* under the scan row and a **Show** row that switches between all
  units and only units with faults. *Clear all faults* moves to the end and appears after a diagnosis.
- Unit page: fault count with protocol and address under the name; *Read again* and *Clear faults of this
  unit* move to the end of the list.
- Host test runner puts the compiler's runtime first on `PATH` on Windows.

## 0.2.4

- Scan logging goes through the CFW host log.

## 0.2.2

- Automatic discovery: CAS vehicle type, functional identification and direct identification of the
  engine unit, with a full address sweep as fallback.
- Back navigation integrated with the CFW Back policy.
- Vehicle photo and PolyForm Noncommercial license.

## 0.2.0

- Fault list shows code and state; the fault page reads the extended data (frequency, mileage, LZ counter,
  environment values) on opening.

## 0.1.0

- Native BMW HMI plugin: scan, fault list, fault text from the catalog, clear per unit or all with
  confirmation and report.
- E/F-series catalog generated from the EDIABAS PRG files.
