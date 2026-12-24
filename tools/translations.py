"""English texts for the catalog.

Many texts of the EDIABAS PRGs are German, even in the English PRG set, and much of the English is a
poor machine translation ("Embassy" for message). tools/de_en.tsv maps each such catalog text, exactly
as the generators write it (ASCII, umlauts dropped), to its English text: one pair per line,
source<TAB>English. Texts without an entry stay as they are.

bmw_catalog.py and bmw_detail.py apply the table when they write the catalog. To apply it to a
catalog that already exists (fault texts, ECU names, extended-data names):
usage: translations.py <catalog dir>
"""
import json
import sys
from pathlib import Path

TABLE = Path(__file__).with_name('de_en.tsv')


def load(path=TABLE):
    table = {}
    if not Path(path).exists():
        return table
    with open(path, encoding='ascii', newline='\n') as f:
        for n, line in enumerate(f, 1):
            line = line.rstrip('\n')
            if not line:
                continue
            de, sep, en = line.partition('\t')
            if not sep or not en or '\t' in en:
                raise ValueError('%s:%d: expected German<TAB>English' % (path, n))
            table[de] = en
    return table


def _rewrite(path, column, table, count):
    """Translate one tab-separated column of a catalog file; other lines and columns stay byte-identical."""
    out = []
    for line in path.read_text(encoding='ascii').split('\n'):
        f = line.split('\t')
        if column(f) is not None:
            i = column(f)
            en = table.get(f[i])
            if en is not None and en != f[i]:
                f[i] = en
                count[0] += 1
            line = '\t'.join(f)
        out.append(line)
    path.write_text('\n'.join(out), encoding='ascii', newline='\n')


def apply_catalog(cat, table):
    cat = Path(cat)
    stats = {}
    for name, files, column in (
            ('dtc', sorted((cat / 'dtc').glob('*.txt')), lambda f: 1 if len(f) == 2 else None),
            ('detail', sorted((cat / 'detail').glob('*.txt')), lambda f: 8 if f[0] == 'U' and len(f) >= 9 else None),
            ('ecus', [cat / 'ecus.tsv'], lambda f: 7 if len(f) >= 8 else None)):
        count = [0]
        for path in files:
            _rewrite(path, column, table, count)
        stats[name] = count[0]
    return stats


def main(cat):
    table = load()
    if not table:
        sys.exit('no translations in %s' % TABLE)
    stats = apply_catalog(cat, table)
    info = Path(cat) / 'catalog.json'
    if info.exists():
        data = json.loads(info.read_text(encoding='ascii'))
        data['translated'] = data.get('translated', 0) + stats['dtc']   # a second run adds nothing
        info.write_text(json.dumps(data, indent=1), encoding='ascii')
    print(json.dumps(stats))


if __name__ == '__main__':
    main(*sys.argv[1:2])
