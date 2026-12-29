"""Convert the paired AMZN level-one sample to signed quote updates, without extracting files."""
import csv
import hashlib
import io
import sys
import zipfile
from decimal import Decimal
from itertools import zip_longest
from urllib.request import urlopen

URL = "https://php.lobsterdata.com/info/sample/LOBSTER_SampleFile_AMZN_2012-06-21_1.zip"


def convert(messages, books):
    previous = [None, None]
    last = -1
    for m, b in zip_longest(messages, books):
        if not m or not b or len(b) != 4:
            raise ValueError("unpaired sample")
        tick = int(Decimal(m[0]) * 1000000000)
        if tick < last:
            raise ValueError("timestamps out of order")
        last = tick
        for side in (0, 1):
            price, qty = map(int, b[2*side:2*side+2])
            if qty <= 0 or price <= 0:
                raise ValueError("empty or invalid quote")
            if (price, qty) != previous[side]:
                previous[side] = price, qty
                yield tick, side, price if side == 0 else -price, qty


if __name__ == "__main__":
    with urlopen(URL, timeout=25) as response:
        raw = response.read(3000001)
    if len(raw) > 3000000:
        raise ValueError("unexpected archive size")
    if hashlib.sha256(raw).hexdigest() != "60f646b628ef73edd37aacde208c992c2454a0012c437a191a0d9cf20b84fd10":
        raise ValueError("historical sample changed; review before replay")
    print("Sample SHA256", hashlib.sha256(raw).hexdigest(), file=sys.stderr)
    with zipfile.ZipFile(io.BytesIO(raw)) as archive:
        def table(kind):
            item, = [i for i in archive.infolist() if kind in i.filename.lower()
                     and i.filename.lower().endswith(".csv") and "__MACOSX" not in i.filename]
            if item.file_size > 50000000:
                raise ValueError("unexpected table size")
            return csv.reader(io.TextIOWrapper(archive.open(item), encoding="ascii"))
        for row in convert(table("message"), table("orderbook")):
            print(*row)
