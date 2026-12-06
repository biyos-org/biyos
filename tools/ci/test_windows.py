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


class WindowsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.headers = root / "include"
        self.sources = root / "src"
        self.header = self.headers / "biyos.h"
        self.source = self.sources / "clock.cpp"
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


if __name__ == "__main__":
    unittest.main()
