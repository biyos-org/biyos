import unittest
from math import inf

import catalog
import fake


def read(header=fake.HEADER):
    return {option.name: option for option in catalog.read(fake.Env(), header)}


class CatalogTest(unittest.TestCase):
    def test_order(self):
        self.assertEqual(
            list(read()),
            ["seed", "maxtime", "level", "steps", "presolve", "repro"],
        )

    def test_int(self):
        seed = read()["seed"]
        self.assertEqual(seed.macro, "BIYOS_OPT_SEED")
        self.assertEqual(seed.id, 1)
        self.assertEqual(seed.kind, "int")
        self.assertEqual(seed.doc, "Seed of every random choice.")
        self.assertEqual(
            (seed.default, seed.lower, seed.upper), (0, 0, 2147483647)
        )
        self.assertEqual(seed.versions, {"since": "0.1.0"})
        self.assertIsNone(seed.replacement)

    def test_double(self):
        maxtime = read()["maxtime"]
        self.assertEqual(maxtime.kind, "double")
        self.assertEqual(
            (maxtime.default, maxtime.lower, maxtime.upper), (inf, 0.0, inf)
        )
        self.assertEqual(
            maxtime.versions, {"since": "0.1.0", "deprecated": "0.2.0"}
        )
        self.assertEqual(maxtime.replacement, "seed")

    def test_enum(self):
        level = read()["level"]
        self.assertEqual(level.kind, "enum")
        self.assertEqual(level.default, "BIYOS_LVL_HIGH")
        self.assertEqual(
            level.values, [("BIYOS_LVL_LOW", "low"), ("BIYOS_LVL_HIGH", "high")]
        )

    def test_flags(self):
        steps = read()["steps"]
        self.assertEqual(steps.kind, "flags")
        self.assertEqual(
            steps.values,
            [
                ("BIYOS_STEPS_DUAL", "dual", 0, "on"),
                ("BIYOS_STEPS_PROBE", "probe", 1, "off"),
                ("BIYOS_STEPS_SCALE", "scale", 63, "automatic"),
            ],
        )

    def test_bool_and_string(self):
        options = read()
        self.assertEqual(options["presolve"].kind, "bool")
        self.assertIs(options["presolve"].default, True)
        self.assertEqual(options["repro"].kind, "string")
        self.assertEqual(options["repro"].default, "")

    def test_missing_option(self):
        header = fake.HEADER.replace("#define BIYOS_OPT_SEED 1\n", "")
        with self.assertRaisesRegex(ValueError, "0 macros .* option 1"):
            read(header)

    def test_missing_value(self):
        header = fake.HEADER.replace("BIYOS_LVL_HIGH 2", "BIYOS_LVL_HIGH 3")
        with self.assertRaisesRegex(ValueError, "0 macros .* high as 2"):
            read(header)

    def test_two_values(self):
        header = fake.HEADER + "#define BIYOS_SIZE_HIGH 2\n"
        with self.assertRaisesRegex(ValueError, "2 macros .* high as 2"):
            read(header)

    def test_value_named_otherwise(self):
        header = fake.HEADER.replace("BIYOS_LVL_LOW", "BIYOS_LVL_SMALL")
        with self.assertRaisesRegex(ValueError, "0 macros .* low as 1"):
            read(header)

    def test_missing_part(self):
        header = fake.HEADER.replace("<< 63", "<< 62")
        with self.assertRaisesRegex(ValueError, "0 macros .* scale"):
            read(header)

    def test_part_beside_value(self):
        header = fake.HEADER + "#define BIYOS_MODE_DUAL 1\n"
        self.assertEqual(read(header)["steps"].values[0][0], "BIYOS_STEPS_DUAL")
