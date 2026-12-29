import unittest
from itch import updates, frames


def msg(k, ref, payload=b''):
    return k.encode()+bytes(10)+ref.to_bytes(8,'big')+payload


def n(x):
    return x.to_bytes(4,'big')


class Decode(unittest.TestCase):
    def test_lifecycle(self):
        rows = [msg('A',1,b'B'+n(20)+b'EXAMPLE '+n(100)),
                msg('X',1,n(2)), msg('E',1,n(3)+bytes(8)),
                msg('U',1,bytes(7)+b'\x02'+n(8)+n(101)),
                msg('C',2,n(5)+bytes(13)),msg('D',2)]
        self.assertEqual(list(updates(rows)),[(0,1,-100,x) for x in (20,18,15)]
                         + [(0,1,-101,x) for x in (8,3,0)])

    def test_partial_frame(self):
        m = msg('D',1)
        self.assertEqual(list(frames(b'\0\x13'+m+b'\0\x13x')), [m])

    def test_unknown_delete(self):
        with self.assertRaises(KeyError):
            list(updates([msg('D',2)]))

    def test_per_symbol_isolation(self):
        from itch import symbols
        def add(loc, name, qty):
            raw = msg('A', 7, b'S'+n(qty)+name.ljust(8)+n(200))
            return b'\x00\x24A'+loc.to_bytes(2,'big')+raw[3:]
        books = list(symbols(add(2,b'TWO',12)+add(1,b'ONE',5)))
        self.assertEqual([(name,list(updates(rows))[0][-1]) for name,rows in books],
                         [('ONE',5),('TWO',12)])
