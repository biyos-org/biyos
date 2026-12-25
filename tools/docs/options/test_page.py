import re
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

    def test_name(self):
        text = entries.named(option("maxtime"))
        self.assertEqual(
            text,
            "[`maxtime`]{#opt-maxtime .name} [double]{.type} "
            "[`BIYOS_OPT_MAXTIME`]{.under} "
            "[id 2, since 0.1.0, deprecated in 0.2.0]{.under}",
        )

    def test_double(self):
        limit = option("maxtime")
        self.assertEqual(entries.shown(limit), "`∞`")
        self.assertEqual(entries.accepted(limit), "[0, ∞]")

    def test_int(self):
        seed = option("seed")
        self.assertEqual(entries.shown(seed), "`0`")
        self.assertEqual(entries.accepted(seed), "[0, 2147483647]")

    def test_enum(self):
        level = option("level")
        self.assertEqual(entries.shown(level), "`high`")
        self.assertEqual(
            entries.accepted(level),
            "`low` (`BIYOS_LVL_LOW`), `high` (`BIYOS_LVL_HIGH`)",
        )

    def test_flags(self):
        steps = option("steps")
        self.assertEqual(entries.shown(steps), "`(0, 0)`")
        self.assertEqual(
            entries.accepted(steps),
            "`dual` (`BIYOS_STEPS_DUAL`, bit 0, on), "
            "`probe` (`BIYOS_STEPS_PROBE`, bit 1, off), "
            "`scale` (`BIYOS_STEPS_SCALE`, bit 63, automatic)",
        )

    def test_bool(self):
        presolve = option("presolve")
        self.assertEqual(entries.shown(presolve), "`true`")
        self.assertEqual(entries.meaning(presolve), presolve.doc)

    def test_string(self):
        repro = option("repro")
        self.assertEqual(entries.shown(repro), "empty")
        self.assertEqual(entries.meaning(repro), repro.doc)

    def test_groups(self):
        self.assertEqual(entries.group_of(option("maxtime")), "Limits")
        self.assertEqual(entries.group_of(option("presolve")), "Presolve")
        self.assertEqual(entries.group_of(option("steps")), "General")

    def test_page(self):
        text = entries.page([option("maxtime"), option("seed")])
        self.assertEqual(
            re.findall("^## .*", text, re.MULTILINE),
            [
                "## General {#sec-option-general}",
                "## Limits {#sec-option-limits}",
            ],
        )
        self.assertEqual(text.count("{.under}"), 6)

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
        self.assertEqual(
            entries.number(9007199254740992.0), "9007199254740992"
        )
        self.assertEqual(entries.number(1e16), "1e16")
        self.assertEqual(entries.number(1.5e300), "1.5e300")
        self.assertEqual(entries.number(float_info.max), LARGEST)
        self.assertEqual(entries.number(-inf), "−∞")
