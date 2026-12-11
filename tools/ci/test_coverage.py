import unittest
from pathlib import PurePosixPath

from coverage import added_lines, hits_of, report, untested

ROOT = PurePosixPath("/work/biyos")
SOURCES = ["library/src", "interfaces/python/src"]
DIFF = """\
diff --git a/library/src/core/env/env.cpp b/library/src/core/env/env.cpp
index 1111111..2222222 100644
--- a/library/src/core/env/env.cpp
+++ b/library/src/core/env/env.cpp
@@ -10,0 +11,6 @@ int start()
+    if (ready)
+    {
+        return fail();
+    }
+
+    return 0;
"""
CPP = """\
SF:/work/biyos/library/src/core/env/env.cpp
DA:10,4
DA:11,4
DA:12,0
DA:13,0
DA:14,0
DA:16,4
LF:6
LH:3
end_of_record
"""
MODULE = "interfaces/python/src/biyos/_env/env.py"
PYTHON_DIFF = f"""\
diff --git a/{MODULE} b/{MODULE}
--- a/{MODULE}
+++ b/{MODULE}
@@ -3,2 +3,3 @@ def start(ready):
     if ready:
-        return 1
+        raise ValueError("ready")
+    return 0
"""
PYTHON = f"""\
SF:{MODULE}
DA:3,1,abc
DA:4,0,def
DA:5,1,ghi
end_of_record
"""
DELETED = """\
diff --git a/library/src/core/env/old.cpp b/library/src/core/env/old.cpp
deleted file mode 100644
index 3333333..0000000
--- a/library/src/core/env/old.cpp
+++ /dev/null
@@ -1,2 +0,0 @@
-int old()
-{
"""
OUTSIDE = DIFF.replace("library/src", "library/tests")


def found(diff, *exports):
    hits = {}
    for export in exports:
        hits_of(export, ROOT, hits)
    return untested(added_lines(diff), hits, SOURCES)


class CoverageTest(unittest.TestCase):
    def test_line_run(self):
        self.assertNotIn(11, found(DIFF, CPP)["library/src/core/env/env.cpp"])

    def test_line_not_run(self):
        self.assertEqual(
            found(DIFF, CPP),
            {"library/src/core/env/env.cpp": {13: "        return fail();"}},
        )

    def test_bare_lines(self):
        lines = found(DIFF, CPP)["library/src/core/env/env.cpp"]
        self.assertNotIn(12, lines)
        self.assertNotIn(14, lines)
        self.assertNotIn(15, lines)

    def test_unmapped_line(self):
        self.assertEqual(found(DIFF, CPP.replace("DA:13,0\n", "")), {})

    def test_run_elsewhere(self):
        other = CPP.replace("DA:13,0", "DA:13,2")
        self.assertEqual(found(DIFF, CPP, other), {})

    def test_relative_export(self):
        self.assertEqual(
            found(PYTHON_DIFF, PYTHON),
            {MODULE: {4: '        raise ValueError("ready")'}},
        )

    def test_deleted_file(self):
        self.assertEqual(found(DELETED, CPP), {})

    def test_outside_sources(self):
        self.assertEqual(found(OUTSIDE, CPP.replace("src", "tests")), {})

    def test_outside_root(self):
        self.assertEqual(found(DIFF, CPP.replace("/work", "/elsewhere")), {})

    def test_report(self):
        self.assertEqual(
            report(found(DIFF, CPP)),
            "## Added lines no test runs\n\n"
            "### library/src/core/env/env.cpp: 1\n\n"
            "```text\n13:         return fail();\n```\n",
        )

    def test_empty_report(self):
        self.assertIn("Every added line runs", report({}))


if __name__ == "__main__":
    unittest.main()
