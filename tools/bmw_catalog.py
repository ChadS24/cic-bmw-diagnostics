"""Build the compact BMW Diagnostics catalog (E and F series) on the PC.

Reads EDIABAS PRG files (host only, never shipped) and writes plain text:
  ecus.tsv   series proto addr var diag sgbd group name
  dtc/<SGBD>.txt   one fault per line: CODEHEX<TAB>text
  catalog.json  statistics / gaps
German texts are written in English where tools/de_en.tsv has them (see translations.py).
usage: bmw_catalog.py <EDIABAS Ecu dir> <English Ecu dir|-> <out dir>
"""
import json
import re
import sys
import unicodedata
from pathlib import Path

import prg
import translations

SERIES = re.compile(r'^[EF]\d\d?[a-z]?$')
FAULT_TABLES = {'FORTTEXTE'}


def ascii_text(s):
    s = s.replace('ß', 'ss')
    s = unicodedata.normalize('NFKD', s).encode('ascii', 'ignore').decode()
    return re.sub(r'\s+', ' ', s).strip()


def var_hex(token):
    """T_GRTB var field: 2 ASCII chars padded with '.', '----' = any."""
    if token in ('----', '', '-'):
        return '*'
    core = token.strip('.')
    return core.encode('ascii').hex().upper() if core else '*'


def index_files(d):
    return {f.name.lower(): f for f in Path(d).iterdir() if f.suffix.lower() in ('.prg', '.grp')}


def english(tr, text):
    return tr.get(text, text)


def faults(path, tr):
    """code -> text, and how many texts tr translated."""
    out, translated = {}, 0
    for name, rows in prg.tables(path, FAULT_TABLES):
        for r in rows:
            try:
                code = int(r['ORT'], 0)
            except (KeyError, ValueError):
                continue
            text = ascii_text(r.get('ORTTEXT', ''))
            text = re.sub(r'^%X\s+' % code, '', text, flags=re.I)  # PRG repeats the code
            if text:
                out[code] = english(tr, text)
                translated += out[code] != text
    return out, translated


def main(ecu_dir, eng_dir, out_dir):
    de = index_files(ecu_dir)
    en = index_files(eng_dir) if eng_dir != '-' else {}
    out = Path(out_dir)
    tr = translations.load()
    (out / 'dtc').mkdir(parents=True, exist_ok=True)
    grtb = dict(prg.tables(de['t_grtb.prg']))
    ecus, missing = [], set()
    for table, proto, key in (('ZUORDNUNGSTABELLE', 'KWP', 'ADR_VAR_DIAG'),
                              ('ZUORDNUNGSTABELLEUDS', 'UDS', 'ADR_INDEX'),
                              ('ZUORDNUNGSTABELLEHYBRID', 'UDS', 'ADR_INDEX')):
        for r in grtb.get(table, []):
            if not SERIES.match(r['BAUREIHE']) or not r['SGBD']:
                continue
            f = r[key].split()
            if proto == 'KWP':
                addr, var, diag = f[0], var_hex(f[1]), f[2]
            else:
                addr, var, diag = f[0], '*', f[1]
            ecus.append((r['BAUREIHE'], proto, addr, var, diag, r['SGBD'], r['GRUPPE'],
                         english(tr, ascii_text(r['STEUERGERAET']))))
    ecus = sorted(set(ecus))
    stats = {'dtc_files': 0, 'dtc_total': 0, 'english': 0}
    translated = 0
    for sgbd in sorted({e[5] for e in ecus}):
        name = sgbd.lower() + '.prg'
        src = en.get(name) or de.get(name)
        if not src:
            missing.add(sgbd)
            continue
        try:
            table, n = faults(src, tr)
        except Exception as ex:  # unreadable PRG: report, keep going
            missing.add(sgbd + ' (' + type(ex).__name__ + ')')
            continue
        if not table:
            missing.add(sgbd + ' (no FORTTEXTE)')
            continue
        (out / 'dtc' / (sgbd + '.txt')).write_text(
            ''.join('%06X\t%s\n' % (c, t) for c, t in sorted(table.items())), encoding='ascii')
        stats['dtc_files'] += 1
        stats['dtc_total'] += len(table)
        stats['english'] += src in en.values()
        translated += n
    with (out / 'ecus.tsv').open('w', encoding='ascii', newline='\n') as f:
        for e in ecus:
            f.write('\t'.join(e) + '\n')
    by = {}
    for e in ecus:
        by.setdefault(e[0], {'KWP': 0, 'UDS': 0})[e[1]] += 1
    stats.update(ecus=len(ecus), series=by, missing_sgbd=sorted(missing), translated=translated)
    (out / 'catalog.json').write_text(json.dumps(stats, indent=1), encoding='ascii')
    print(json.dumps({k: v for k, v in stats.items() if k != 'missing_sgbd'}))
    print('missing sgbd:', len(missing))


if __name__ == '__main__':
    main(*sys.argv[1:4])
