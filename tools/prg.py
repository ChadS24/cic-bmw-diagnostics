"""Minimal BMW EDIABAS .prg/.grp reader: table access only (host tool)."""
import struct
from pathlib import Path


def _open(path):
    raw = Path(path).read_bytes()
    return raw, bytes(b ^ 0xF7 for b in raw)


def table_names(path):
    raw, data = _open(path)
    off = struct.unpack_from('<I', raw, 0x84)[0]
    count = struct.unpack_from('<I', data, off)[0]
    return [data[off + 4 + i * 80:off + 4 + i * 80 + 64].split(b"\0")[0].decode('cp1252')
            for i in range(count)]


def tables(path, wanted=None):
    """Yield (name, rows) where rows is a list of dicts keyed by header."""
    raw, data = _open(path)
    off = struct.unpack_from('<I', raw, 0x84)[0]
    count = struct.unpack_from('<I', data, off)[0]
    for i in range(count):
        row = off + 4 + i * 80
        name = data[row:row + 64].split(b"\0")[0].decode('cp1252')
        if wanted is not None and name not in wanted:
            continue
        pos, _, cols, rows = struct.unpack_from('<4I', data, row + 64)
        cells = []
        for _ in range((rows + 1) * cols):
            end = data.index(0, pos)
            cells.append(data[pos:end].decode('cp1252'))
            pos = end + 1
        head = cells[:cols]
        yield name, [dict(zip(head, cells[k:k + cols])) for k in range(cols, len(cells), cols)]
