import tempfile
import unittest
from pathlib import Path

import table

TABLE = """namespace
{
constexpr std::array kLevels{
    EnumValue{.number = BIYOS_LEVEL_LOW, .name = "low"},
    EnumValue{.number = BIYOS_LEVEL_HIGH, .name = "high"},
};
constexpr std::array kSteps{
    FlagPart{
        .bit = BIYOS_STEPS_DUAL,
        .name = "dual",
        .default_value = PartDefault::On,
    },
    FlagPart{.bit = BIYOS_STEPS_SCALE, .name = "scale", .default_value = PartDefault::Automatic},
};

constexpr std::array kTable{
    OptionSpec{
        .id = Option::Seed,
        .name = "seed",
        .rule = IntRule{.default_value = 0, .lower = 0},
        .doc = "Seed of every "
               "random choice.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::MaxTime,
        .name = "maxtime",
        .rule = DoubleRule{.default_value = kInfinity, .lower = kTiniest},
        .doc =
            "Wall time "
            "limit.",
        .versions = {.since = {0, 1, 0}, .deprecated = {0, 2, 0}},
        .replacement = Option::Seed,
    },
    OptionSpec{
        .id = Option::Level,
        .name = "level",
        .rule = EnumRule{.default_value = BIYOS_LEVEL_LOW, .values = kLevels},
        .doc = "Level.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::Steps,
        .name = "steps",
        .rule = FlagsRule{.parts = kSteps},
        .doc = "Steps.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::Delta,
        .name = "delta",
        .rule = DoubleRule{.default_value = kEpsilon, .lower = kTiniest, .upper = kLargest},
        .doc = "Delta.",
        .versions = {.since = {0, 1, 0}},
    },
};
}
"""

HEADER = """enum class Option
{
    Seed = BIYOS_OPT_SEED,
    MaxTime = BIYOS_OPT_MAXTIME,
    Level = BIYOS_OPT_LEVEL,
    Steps = BIYOS_OPT_STEPS,
    Delta = BIYOS_OPT_DELTA,
};

struct IntRule
{
    int default_value;
    int lower = (std::numeric_limits<int>::min)();
    int upper = (std::numeric_limits<int>::max)();
};

struct DoubleRule
{
    double default_value;
    double lower = -kInfinity;
    double upper = kInfinity;
};
"""

PUBLIC = """#define BIYOS_OPT_SEED 1
#define BIYOS_OPT_MAXTIME 2
#define BIYOS_OPT_LEVEL 3
#define BIYOS_OPT_STEPS 4
#define BIYOS_OPT_DELTA 5

#define BIYOS_STEPS_DUAL ((BIYOS_mask)1 << 0)
#define BIYOS_STEPS_SCALE ((BIYOS_mask)1 << 1)
"""


class OptionTableTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        library = Path(self.tmp.name)
        files = {
            "src/core/options/table.cpp": TABLE,
            "src/core/options/options.hpp": HEADER,
            "include/biyos/biyos.h": PUBLIC,
        }
        for name, text in files.items():
            (library / name).parent.mkdir(parents=True, exist_ok=True)
            (library / name).write_text(text)
        self.options = table.read(library)

    def tearDown(self):
        self.tmp.cleanup()

    def test_rows(self):
        names = [(o.name, o.macro, o.id, o.kind) for o in self.options]
        self.assertEqual(
            names,
            [
                ("seed", "BIYOS_OPT_SEED", 1, "int"),
                ("maxtime", "BIYOS_OPT_MAXTIME", 2, "double"),
                ("level", "BIYOS_OPT_LEVEL", 3, "enum"),
                ("steps", "BIYOS_OPT_STEPS", 4, "flags"),
                ("delta", "BIYOS_OPT_DELTA", 5, "double"),
            ],
        )

    def test_rules(self):
        seed, limit, level, steps, delta = self.options
        self.assertEqual(
            (seed.default, seed.lower, seed.upper), ("0", "0", "2147483647")
        )
        self.assertEqual(
            (limit.default, limit.lower, limit.upper),
            ("infinity", "5e-324", "infinity"),
        )
        self.assertEqual(
            (delta.default, delta.lower, delta.upper),
            ("2.220446049250313e-16", "5e-324", "1.7976931348623157e+308"),
        )
        self.assertEqual(level.default, "BIYOS_LEVEL_LOW")
        self.assertEqual(
            level.values,
            [("BIYOS_LEVEL_LOW", "low"), ("BIYOS_LEVEL_HIGH", "high")],
        )
        self.assertEqual(steps.default, "")
        self.assertEqual(
            steps.values,
            [
                ("BIYOS_STEPS_DUAL", "dual", 0, "on"),
                ("BIYOS_STEPS_SCALE", "scale", 1, "automatic"),
            ],
        )

    def test_unknown(self):
        library = Path(self.tmp.name)
        source = library / "src" / "core" / "options" / "table.cpp"
        for name in ("kHuge", "-kHuge"):
            source.write_text(TABLE.replace("kTiniest", name))
            with self.assertRaisesRegex(ValueError, "kHuge"):
                table.read(library)

    def test_texts(self):
        seed, limit, _, _, _ = self.options
        self.assertEqual(seed.doc, "Seed of every random choice.")
        self.assertEqual(limit.doc, "Wall time limit.")
        self.assertEqual(
            limit.versions, {"since": "0.1.0", "deprecated": "0.2.0"}
        )
        self.assertEqual(limit.replacement, "Seed")
