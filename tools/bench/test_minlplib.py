import tempfile
import unittest
from pathlib import Path

from minlplib import HEADER, optimum_of, regenerate
from run import names_in, parse_list

COLUMNS = "name;nbinvars;nintvars;gap;primalbound"
CSV = f"""{COLUMNS}
alan;0;0;0.0;2.925
ex1;0;0;0.0;-1.5e-05
wide;0;0;0.5;10.0
near;0;0;-1e-07;7.0
bin;3;0;0.0;1.0
int;0;2;0.0;1.0
nobound;0;0;inf;
unlisted;0;0;0.0;1.0
"""
SHA = "0" * 64
LIST = f"""# MINLPLib
# A last field nl marks a file read and written as NL.
alan https://example.org/alan.nl {SHA} nl
bin https://example.org/bin.nl {SHA} nl opt=1
ex1 https://example.org/ex1.nl {SHA} nl opt=3
int https://example.org/int.nl {SHA} nl
missing https://example.org/missing.nl {SHA} nl
near https://example.org/near.nl {SHA} nl
nobound https://example.org/nobound.nl {SHA} nl
wide https://example.org/wide.nl {SHA} nl
"""
SUBSET = ["alan", "ex1", "near", "nobound", "wide"]
OPTIMA = {"alan": "2.925", "ex1": "-1.5e-05", "near": "7.0"}


class MinlplibTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.csv = root / "instancedata.csv"
        self.csv.write_text(CSV)
        self.list = root / "minlplib.txt"
        self.list.write_text(LIST)
        self.subset = root / "minlplib-nlp.txt"

    def tearDown(self):
        self.tmp.cleanup()

    def regenerated(self):
        return regenerate(self.csv, self.list, self.subset)

    def test_subset(self):
        self.assertEqual(self.regenerated(), SUBSET)
        self.assertEqual(names_in(self.subset), SUBSET)
        lines = self.subset.read_text().splitlines()
        self.assertEqual(lines[: len(HEADER)], list(HEADER))

    def test_optima(self):
        self.regenerated()
        found = {
            instance.name: instance.optimum
            for instance in parse_list(self.list)
            if instance.optimum
        }
        self.assertEqual(found, OPTIMA)

    def test_list_kept(self):
        self.regenerated()
        lines = self.list.read_text().splitlines()
        stripped = [line.split(" opt=")[0] for line in lines]
        original = [line.split(" opt=")[0] for line in LIST.splitlines()]
        self.assertEqual(stripped, original)

    def test_again(self):
        self.regenerated()
        first = (self.list.read_text(), self.subset.read_text())
        self.regenerated()
        second = (self.list.read_text(), self.subset.read_text())
        self.assertEqual(first, second)

    def test_optimum(self):
        cases = {
            "solved": ({"gap": "0.0", "primalbound": "4"}, "4.0"),
            "within": ({"gap": "1e-06", "primalbound": "4"}, "4.0"),
            "open": ({"gap": "2e-06", "primalbound": "4"}, None),
            "nan": ({"gap": "nan", "primalbound": "4"}, None),
            "empty": ({"gap": "", "primalbound": "4"}, None),
            "infinite": ({"gap": "0", "primalbound": "-inf"}, None),
            "word": ({"gap": "0", "primalbound": "low"}, None),
        }
        for name, (row, expected) in cases.items():
            with self.subTest(name):
                self.assertEqual(optimum_of(row), expected)


if __name__ == "__main__":
    unittest.main()
