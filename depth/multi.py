"""Replay the five most active displayed books in a single pinned sample."""
import csv
import io
import itertools
from pathlib import Path
import subprocess
import sys

from itch import sample, symbols, updates


def run(symbol, messages):
    feed = list(updates(messages))
    payload = ''.join('%d %d %d %d\n' % row for row in feed)
    result = subprocess.run(['./recover'], input=payload, text=True,
                            stdout=subprocess.PIPE, check=True, timeout=25)
    meta, table = result.stdout.split('\n', 1)
    summary = dict(field.split('=') for field in meta.split())
    rows = list(csv.DictReader(io.StringIO(table)))
    expected = ['jump_snapshot', 'heartbeat_snapshot', 'heartbeat_replay', 'heartbeat_adaptive']
    if ([row['policy'] for row in rows] != expected or
            len({row['trials'] for row in rows}) != 1 or
            int(summary['events']) != len(feed) or int(rows[0]['trials']) < 10):
        raise ValueError('incomplete comparison for ' + symbol)
    if symbol == 'SAP' and (len(feed) != 30171 or int(summary['peak_levels']) != 24):
        raise ValueError('SAP regression')
    return [dict(symbol=symbol, **summary, **row) for row in rows]


def main():
    rows = []
    for symbol, messages in itertools.islice(symbols(sample()), 5):
        rows.extend(run(symbol, messages))
    if len({r['symbol'] for r in rows}) != 5 or rows[0]['symbol'] != 'SAP':
        raise ValueError('unexpected symbol set')
    output = io.StringIO()
    writer = csv.DictWriter(output, fieldnames=rows[0].keys(), lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
    print(output.getvalue(), end='')
    golden = Path('multisymbol.csv')
    if golden.exists() and golden.read_text() != output.getvalue():
        sys.exit('recovery metrics changed; inspect differences')


if __name__ == '__main__':
    main()
