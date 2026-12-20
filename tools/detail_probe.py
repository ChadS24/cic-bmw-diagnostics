"""Learn the KWP FS_LESEN_DETAIL byte layout of an SGBD from the EdiabasLib oracle."""
import json
import os
import subprocess
import sys
from pathlib import Path

EXE = Path(__file__).resolve().parents[2] / 'cic-n57-monitor/out/reference/bin/net8.0-windows10.0.26100.0/Reference.dll'
ECU = 'C:/EDIABAS/ECU/'


def oracle(prg, code, status, body):
    raw = bytes([0x57, 1, code >> 8, code & 255, status]) + bytes(body)
    out = subprocess.run(['dotnet', str(EXE), prg, 'FS_LESEN_DETAIL', '0x%04X' % code],
                         env=dict(os.environ, BENCH_RAW=raw.hex()), capture_output=True, text=True).stdout
    d = json.loads(out)
    sets = d.get('results', [])
    status_ok = bool(sets) and sets[-1].get('JOB_STATUS') == 'OKAY'
    return status_ok, (sets[1] if len(sets) > 1 else {}), d.get('error')


def probe(sgbd, code, status=0x21, n=40):
    body = [0x11 + i * 3 for i in range(n)]            # distinct, < 0x100
    best = None
    for size in range(4, n):
        ok, r, err = oracle(ECU + sgbd + '.prg', code, status, body[:size])
        if ok:
            best = (size, r)
            break
    return best


if __name__ == '__main__':
    sgbd, code = sys.argv[1], int(sys.argv[2], 16)
    res = probe(sgbd, code)
    if not res:
        print('no accepted length')
    else:
        size, r = res
        print('body size', size)
        for k, v in r.items():
            if k.startswith(('F_HFK', 'F_LZ', 'F_UW', 'F_PCODE', 'F_ART', 'F_SYMPTOM_NR')) and not k.endswith('TEXT'):
                print(k, v)
