import unittest
from math import inf
from pathlib import Path
from sys import float_info

import catalog
import entries
import fake

LARGEST = "1.7976931348623157e308"


def option(name):
    options = catalog.read(fake.Env(), fake.HEADER)
    return next(found for found in options if found.name == name)


class OptionsPageTest(unittest.TestCase):
    def test_targets(self):
        found = entries.targets([option("maxtime")], Path("reference"))
        self.assertEqual(
            found, {"maxtime": "reference/options.qmd#opt-maxtime"}
        )

    def test_double(self):
        text = entries.entry(option("maxtime"))
        self.assertIn("## `maxtime` {#opt-maxtime .api .unnumbered}", text)
        self.assertIn(
            "| [`BIYOS_OPT_MAXTIME`]{.name} | [2]{.value} | double "
            "| [`∞`]{.unbroken} | [0, ∞] |",
            text,
        )
        self.assertIn("[Since 0.1.0]{.since}", text)

    def test_int(self):
        seed = option("seed")
        self.assertEqual(entries.shown(seed), "`0`")
        self.assertEqual(entries.accepted(seed), "[0, 2147483647]")

    def test_enum(self):
        level = option("level")
        self.assertEqual(entries.shown(level), "`BIYOS_LVL_HIGH`")
        self.assertEqual(
            entries.accepted(level),
            "[`BIYOS_LVL_LOW`]{.unbroken} (low), "
            "[`BIYOS_LVL_HIGH`]{.unbroken} (high)",
        )

    def test_flags(self):
        steps = option("steps")
        self.assertEqual(entries.shown(steps), "`(0, 0)`")
        self.assertEqual(
            entries.accepted(steps),
            "[`BIYOS_STEPS_DUAL`]{.unbroken} (dual, bit 0, on), "
            "[`BIYOS_STEPS_PROBE`]{.unbroken} (probe, bit 1, off), "
            "[`BIYOS_STEPS_SCALE`]{.unbroken} (scale, bit 63, automatic)",
        )

    def test_bool(self):
        presolve = option("presolve")
        self.assertEqual(entries.shown(presolve), "`true`")
        self.assertEqual(entries.accepted(presolve), "`true`, `false`")

    def test_string(self):
        repro = option("repro")
        self.assertEqual(entries.shown(repro), "empty")
        self.assertEqual(entries.accepted(repro), "any string")

    def test_history(self):
        found = entries.history(option("maxtime"))
        self.assertIn("deprecated in 0.2.0", found)

    def test_numbers(self):
        self.assertEqual(entries.number(1e-6), "1e-6")
        self.assertEqual(entries.number(0.01), "1e-2")
        self.assertEqual(
            entries.number(2.220446049250313e-16), "2.220446049250313e-16"
        )
        self.assertEqual(entries.number(5e-324), "5e-324")
        self.assertEqual(entries.number(0.5), "0.5")
        self.assertEqual(
            entries.number(0.9999999999999999), "0.9999999999999999"
        )
        self.assertEqual(entries.number(1000.0), "1000")
        self.assertEqual(entries.number(2147483647), "2147483647")
        self.assertEqual(
            entries.number(9223372036854775807), "9223372036854775807"
        )
        self.assertEqual(entries.number(9007199254740992.0), "9007199254740992")
        self.assertEqual(entries.number(1e16), "1e16")
        self.assertEqual(entries.number(1.5e300), "1.5e300")
        self.assertEqual(entries.number(float_info.max), LARGEST)
        self.assertEqual(entries.number(-inf), "−∞")
