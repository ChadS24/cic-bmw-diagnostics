"""Learn and VERIFY the KWP FS_LESEN_DETAIL layout of each SGBD with the EdiabasLib oracle.

For every KWP SGBD of the catalog: derive the byte positions (frequency, counter, km) by feeding a
response of distinct bytes to the PRG job, derive the environment-value (UW) list per fault from the
PRG tables, then check on up to 3 faults that our decoding equals the oracle's. Only SGBDs that pass
get catalog/detail/<SGBD>.txt:
  P<TAB>hfk<TAB>lz<TAB>km<TAB>uw      body offsets (body[0] = byte after the status), -1 = absent
  U<TAB>uwnr<TAB>width<TAB>signed<TAB>mul<TAB>div<TAB>add<TAB>unit<TAB>name
  M<TAB>ORT6|default<TAB>uwnr,uwnr...
Names are written in English where tools/de_en.tsv has them (see translations.py).
usage: bmw_detail.py <catalog dir> [--jobs N]
"""
import os
import re
import sys
import unicodedata
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import detail_probe as dp
import prg
import translations

TR = translations.load()

WIDTH = {'unsigned char': (1, 0), 'signed char': (1, 1), 'unsigned int': (2, 0), 'unsigned integer': (2, 0),
         'signed int': (2, 1), 'signed integer': (2, 1), 'unsigned long': (4, 0), 'signed long': (4, 1)}


def asc(s):
    s = unicodedata.normalize('NFKD', s.replace('ß', 'ss')).encode('ascii', 'ignore').decode()
    return re.sub(r'[\t\r\n]+', ' ', s).strip()


def num(x):
    try:
        return int(x, 0)
    except ValueError:
        return None


def load(prgpath):
    t = dict(prg.tables(prgpath, {'FORTTEXTE', 'FUMWELTTEXTE', 'FUMWELTMATRIX'}))
    uw = {}
    for r in t.get('FUMWELTTEXTE', []):
        n = num(r['UWNR'])
        w = WIDTH.get(r['UWTYP'])
        if n is None or not w:
            continue
        try:
            uw[n] = dict(width=w[0], signed=2 if r['UW_EINH'].strip().lower() == 'hex' else w[1], mul=float(r['MUL']), div=float(r['DIV']),
                         add=float(r['ADD']), unit=asc(r['UW_EINH']), name=TR.get(asc(r['UWTEXT']), asc(r['UWTEXT'])))
        except ValueError:
            pass
    faults = t.get('FORTTEXTE', [])
    matrix = {}
    for r in t.get('FUMWELTMATRIX', []):
        ids = [r[k] for k in sorted((k for k in r if k.endswith('_NR')), key=lambda k: int(re.findall(r'\d+', k)[0]))]
        matrix[r['ORT']] = ids
    return uw, faults, matrix


def uw_list(fault, matrix):
    cols = sorted((k for k in fault if re.fullmatch(r'UW_\d+', k)), key=lambda k: int(k[3:]))
    ids = [fault[k] for k in cols] if cols else matrix.get(fault['ORT'], matrix.get('default', []))
    return [num(i) for i in ids]


def decode(body, pos, ids, uw):
    out, p = [], pos['uw']
    for i in ids:
        u = uw.get(i)
        if u is None:
            continue
        chunk = bytes(body[p:p + u['width']])
        p += u['width']
        if u['signed'] == 2:                      # unit "hex": shown as bytes, not scaled
            out.append(chunk.hex().upper())
            continue
        raw = int.from_bytes(chunk, 'big', signed=bool(u['signed']))
        out.append(raw * u['mul'] / u['div'] + u['add'])
    return out


def learn(sgbd, ecu_dir):
    path = ecu_dir + sgbd + '.prg'
    uw, faults, matrix = load(path)
    faults = [f for f in faults if num(f['ORT']) is not None and num(f['ORT']) < 0x10000]
    if not faults:
        return None, 'no faults'
    picks = [faults[0], faults[len(faults) // 2], faults[-1]]
    pos = None
    for f in picks:
        code = num(f['ORT'])
        ids = uw_list(f, matrix)
        base = sum(uw[i]['width'] for i in ids if i in uw)
        found = None
        for size in range(max(3, base), base + 14):
            body = [0x11 + 3 * i for i in range(size)]
            ok, r, _ = dp.oracle(path, code, 0x21, body)
            if ok:
                found = (body, r)
                break
        if not found:
            return None, 'no accepted length'
        body, r = found
        hfk = body.index(r['F_HFK']) if r.get('F_HFK') in body else -1
        lz = body.index(r['F_LZ']) if r.get('F_LZ', -1) in body else -1
        kmv = r.get('F_UW_KM', 0) // 8
        km = next((i for i in range(len(body) - 1) if body[i] * 256 + body[i + 1] == kmv), -1)
        if hfk < 0 or km < 0:
            return None, 'positions not found'
        cur = dict(hfk=hfk, lz=lz, km=km, uw=km + 2)
        if pos and cur != pos:
            return None, 'layout varies per fault'
        pos = cur
        if len(body) != pos['uw'] + base:
            return None, 'size mismatch'
        mine = decode(body, pos, ids, uw)
        theirs = [r[k] for k in sorted((k for k in r if re.fullmatch(r'F_UW\d+_WERT', k)), key=lambda k: int(k[4:-5]))]
        if len(mine) != len(theirs) or any((a != str(b).upper()) if isinstance(a, str) else (isinstance(b, str) or abs(a - b) > 1e-6 * max(1, abs(b))) for a, b in zip(mine, theirs)):
            return None, 'values differ'
    return (pos, uw, faults, matrix), 'ok'


def write(out, sgbd, data):
    pos, uw, faults, matrix = data
    lines = ['P\t%d\t%d\t%d\t%d' % (pos['hfk'], pos['lz'], pos['km'], pos['uw'])]
    used = set()
    ml = []
    for f in faults:
        code = num(f['ORT'])
        ids = [i for i in uw_list(f, matrix) if i in uw]
        used.update(ids)
        if ids:
            ml.append('M\t%06X\t%s' % (code, ','.join('%X' % i for i in ids)))
    if not any(f['ORT'] in matrix for f in faults) and 'default' in matrix:
        ids = [i for i in uw_list({'ORT': 'default'}, matrix) if i in uw]
        used.update(ids)
        ml.append('M\tdefault\t%s' % ','.join('%X' % i for i in ids))
    for i in sorted(used):
        u = uw[i]
        lines.append('U\t%X\t%d\t%d\t%g\t%g\t%g\t%s\t%s' % (i, u['width'], u['signed'], u['mul'], u['div'], u['add'], u['unit'], u['name']))
    (out / (sgbd + '.txt')).write_text('\n'.join(lines + ml) + '\n', encoding='ascii')


def main():
    cat = Path(sys.argv[1])
    jobs = int(sys.argv[sys.argv.index('--jobs') + 1]) if '--jobs' in sys.argv else 6
    out = cat / 'detail'
    out.mkdir(exist_ok=True)
    sg = sorted({l.split('\t')[5] for l in open(cat / 'ecus.tsv') if l.split('\t')[1] == 'KWP'})
    names = {f.lower(): f for f in os.listdir(dp.ECU)}
    sg = [s for s in sg if s.lower() + '.prg' in names and (cat / 'dtc' / (s + '.txt')).exists()]

    def work(s):
        try:
            data, why = learn(names[s.lower() + '.prg'][:-4], dp.ECU)
        except Exception as ex:   # keep going; report
            return s, None, type(ex).__name__ + ': ' + str(ex)[:60]
        return s, data, why
    stats = {}
    with ThreadPoolExecutor(jobs) as ex:
        for s, data, why in ex.map(work, sg):
            stats.setdefault(why, []).append(s)
            if data:
                write(out, s, data)
    for why, l in stats.items():
        print(why, len(l), l[:6])


if __name__ == '__main__':
    main()
