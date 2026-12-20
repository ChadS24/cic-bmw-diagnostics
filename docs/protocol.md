# Protocol notes

| Step | KWP2000 (E series) | UDS (F series) |
|---|---|---|
| Ident request | `1A 80` | `22 F1 50` |
| Ident reply | `5A 80 <8 bytes> <diag16> <var 2 ASCII>...` (DDE in the car: diag `0010`, var `5744`) | `62 F1 50 <index24>` (EdiabasLib oracle, F01) |
| Catalog key | address + diag + var (`*` = any) | address + index |
| Fault read | `18 02 FF FF` -> `58 NN {code16 status}*NN` | `19 02 FF` -> `59 02 mask {code24 status}*` |
| Clear | `14 FF 00` -> `54 FF 00` | `14 FF FF FF` -> `54` |

Tester address F7 (F7/FA reach PT-CAN; F4 only K-CAN). Chassis (`BAUREIHE`) in T_GRTB is not exclusive:
E87 SGBDs such as JBBF87 serve E90 too, so the scan matches by identity and ignores the chassis.

The status byte is shown raw for KWP (bit meaning still to be verified against the oracle). UDS uses
ISO 14229 bits (failed, confirmed, lamp).

Open points: functional (0xDF) broadcast scan, extended fault data (KWP `17 <code>`), response timing of
real ECUs, fault texts in Spanish/English.

## Extended data (KWP `17 <code16>` -> `57 01 <code16> <status> <body>`)

Layout is not uniform. `tools/bmw_detail.py` feeds a response of distinct bytes to the PRG job
`FS_LESEN_DETAIL`, finds where the frequency (HFK), LZ counter and km (x8) are, takes the environment
list per fault from `FORTTEXTE` (UW_1..24, DDE family) or `FUMWELTMATRIX`, and keeps an SGBD only if our
decoding equals the oracle on three faults (171 of 375 KWP SGBDs; DDE D73N57B0 included). Failures:
variable art/symptom bytes, digital bit environments, positions not found. Those units show "format not
verified" instead of guessing. KWP status byte: bit6 present, bit5 stored, bit7 lamp.
