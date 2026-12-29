"""Read a bounded gzip prefix of Nasdaq ITCH 5.0. Never persist the raw feed."""
from collections import defaultdict
from hashlib import sha256
from urllib.request import Request, urlopen
import sys
import zlib

URL = 'https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/01302019.NASDAQ_ITCH50.gz'
LIMIT = 8 * 1024 * 1024


def frames(data):
    i = 0
    while i+2 <= len(data):
        size = int.from_bytes(data[i:i+2], 'big')
        if size < 11 or size > 128:
            raise ValueError('invalid ITCH framing')
        i += 2
        if i+size > len(data):
            return  # the range ends mid-message
        yield data[i:i+size]
        i += size


def symbols(data):
    grouped = defaultdict(list)
    names = {}
    for msg in frames(data):
        kind = chr(msg[0])
        loc = int.from_bytes(msg[1:3], 'big')
        if kind in 'AF':
            names[loc] = msg[24:32].decode('ascii').strip()
        if kind in 'AFECXDU':
            grouped[loc].append(msg)
    for loc in sorted(grouped, key=lambda k: (-len(grouped[k]), k)):
        yield names[loc], grouped[loc]


def decode(data):
    return next(symbols(data))[1]


def updates(messages):
    # Replacement gets a new exchange ID but reuses the logical slot atomically.
    live = {}
    serial = 0
    for m in messages:
        def u(i, size=4):
            return int.from_bytes(m[i:i+size], 'big')
        k, ref = chr(m[0]), u(11, 8)
        if len(m) != dict(A=36,F=40,E=31,C=36,X=23,D=19,U=35)[k]:
            raise ValueError('unexpected length')
        if k in 'AF':
            if m[19] not in b'BS':
                raise ValueError('unknown side')
            serial += 1
            slot, tick, qty = serial, (-1 if m[19] == 66 else 1)*u(32), u(20)
        else:
            slot, tick, qty = live.pop(ref)
            if k == 'U':
                ref = u(19, 8)
                qty, tick = u(27), (-1 if tick < 0 else 1)*u(31)
            elif k == 'D':
                qty = 0
            else:
                qty -= u(19)
        if qty < 0 or ref in live or (k in 'AFU' and qty == 0):
            raise ValueError('invalid order transition')
        if qty:
            live[ref] = slot, tick, qty
        yield u(5, 6), slot, tick, qty


def sample():
    req = Request(URL, headers={'Range': f'bytes=0-{LIMIT-1}'})
    with urlopen(req, timeout=40) as stream:
        raw = stream.read(LIMIT)
    if len(raw) != LIMIT:
        raise ValueError('short prefix')
    if sha256(raw).hexdigest() != '4c2f69da25094ed5057d5fd44f0bede9fe84483d26b99037946c5c0bf2771767':
        raise ValueError('historical ITCH sample changed')
    print('prefix SHA256', sha256(raw).hexdigest(), file=sys.stderr)
    return zlib.decompressobj(31).decompress(raw, 96*1024*1024)

if __name__ == '__main__':
    for row in updates(decode(sample())):
        print(*row)
