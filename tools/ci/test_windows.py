import tempfile
import unittest
from pathlib import Path

from windows import check

HEADER = (
    "typedef struct BIYOS_ldlrep\n"
    "{\n"
    "    BIYOS_index npert;\n"
    "} BIYOS_ldlrep;\n"
)
SOURCE = (
    "#if defined(_WIN32)\n"
    "#define NOMINMAX\n"
    "#define WIN32_LEAN_AND_MEAN\n"
    "#include <windows.h>\n"
    "#endif\n"
)
QUOTED = (
    "TEST(FormatTest, Quoted)\n"
    "{\n"
    '    EXPECT_EQ(line, R"({\\"a\\"})");\n'
    "}\n"
)


class WindowsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.headers = root / "include"
        self.sources = root / "src"
        self.header = self.headers / "biyos.h"
        self.source = self.sources / "clock.cpp"
        self.format = self.sources / "test_format.cpp"
        self.write(self.header, HEADER)
        self.write(self.source, SOURCE)

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, path, text):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def problems(self):
        return check(self.headers, [self.sources])

    def test_clean(self):
        self.assertEqual(self.problems(), [])

    def test_macro_field(self):
        self.write(self.header, HEADER.replace("npert", "small"))
        self.assertEqual(
            self.problems(),
            [f"{self.header}:3: small is a windows.h macro"],
        )

    def test_longer_name(self):
        self.write(self.header, HEADER.replace("npert", "smallest"))
        self.assertEqual(self.problems(), [])

    def test_missing_guard(self):
        self.write(self.source, SOURCE.replace("#define NOMINMAX\n", ""))
        self.assertEqual(
            self.problems(), [f"{self.source}: windows.h before NOMINMAX"]
        )

    def test_late_guard(self):
        late = SOURCE.replace("#define WIN32_LEAN_AND_MEAN\n", "")
        late += "#define WIN32_LEAN_AND_MEAN\n"
        self.write(self.source, late)
        self.assertEqual(
            self.problems(),
            [f"{self.source}: windows.h before WIN32_LEAN_AND_MEAN"],
        )

    def test_capital_include(self):
        capital = SOURCE.replace("<windows.h>", "<Windows.h>")
        self.write(self.source, capital.replace("#define NOMINMAX\n", ""))
        self.assertEqual(
            self.problems(), [f"{self.source}: windows.h before NOMINMAX"]
        )

    def raw(self, text):
        self.write(self.format, text)
        return self.problems()

    def test_raw_in_macro(self):
        self.assertEqual(
            self.raw(QUOTED),
            [f"{self.format}:3: raw string in a macro"],
        )

    def test_raw_in_nested_function(self):
        self.assertEqual(len(self.raw('EXPECT_EQ(f(R"(x)"), y);\n')), 1)

    def test_raw_constant(self):
        self.assertEqual(self.raw('const std::string kLine = R"(x)";\n'), [])

    def test_raw_in_function(self):
        self.assertEqual(self.raw('append(line, R"(x)");\n'), [])

    def test_raw_in_comment(self):
        line = '// EXPECT_EQ(a, R"(x)");\n/* EXPECT_EQ(a, R"(x)"); */\n'
        self.assertEqual(self.raw(line), [])

    def test_raw_in_string(self):
        self.assertEqual(self.raw('EXPECT_EQ(a, "R\\"(x)");\n'), [])

    def test_parenthesis_literal(self):
        text = "EXPECT_EQ(c, '(');\nEXPECT_EQ(s, \"(\");\n"
        self.assertEqual(self.raw(text + 'f(R"(x)");\n'), [])

    def test_raw_on_lines(self):
        text = 'f(R"x(\nEXPECT_EQ( ) " (\n)x");\nEXPECT_EQ(a, R"(y)");\n'
        self.assertEqual(
            self.raw(text),
            [f"{self.format}:4: raw string in a macro"],
        )

    def test_raw_prefixes(self):
        for prefix in ("u8", "u", "U", "L"):
            with self.subTest(prefix=prefix):
                text = f'EXPECT_EQ(a, {prefix}R"(x)");\n'
                self.assertEqual(len(self.raw(text)), 1)


if __name__ == "__main__":
    unittest.main()
