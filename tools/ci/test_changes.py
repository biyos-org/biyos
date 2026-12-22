import unittest

from changes import AREAS, flags


def on(paths, everything=False):
    return {area for area, value in flags(paths, everything).items() if value}


class ChangeTest(unittest.TestCase):
    def test_docs(self):
        self.assertEqual(on(["docs/index.qmd"]), {"docs"})

    def test_source(self):
        self.assertEqual(
            on(["library/src/expr/graph/node.cpp"]), {"cpp", "format", "python"}
        )

    def test_examples(self):
        self.assertEqual(
            on(["examples/CMakeLists.txt"]), {"cpp", "python", "docs"}
        )

    def test_c_example(self):
        self.assertEqual(
            on(["examples/code/c/start.c"]),
            {"cpp", "format", "python", "docs"},
        )

    def test_bench(self):
        self.assertEqual(on(["bench/CMakeLists.txt"]), {"cpp"})
        self.assertEqual(on(["bench/roundtrip.cpp"]), {"cpp", "format"})

    def test_cli(self):
        self.assertEqual(on(["cli/test/flag.cmake"]), {"cpp"})
        self.assertEqual(on(["cli/src/main.cpp"]), {"cpp", "format"})

    def test_python_example(self):
        self.assertEqual(
            on(["examples/code/python/start.py"]), {"python", "docs"}
        )

    def test_options(self):
        self.assertNotIn("docs", on(["library/src/core/options/table.cpp"]))

    def test_header(self):
        self.assertEqual(
            on(["library/include/biyos/biyos.h"]),
            {"cpp", "format", "python", "julia", "docs"},
        )

    def test_package(self):
        self.assertEqual(
            on(["interfaces/python/src/biyos/_capi.py"]),
            {"python", "types", "docs"},
        )

    def test_python_tests(self):
        self.assertEqual(
            on(["interfaces/python/tests/env/test_env.py"]),
            {"python", "docs"},
        )

    def test_probe(self):
        self.assertEqual(
            on(["interfaces/python/tests/binding/forms.py"]),
            {"python", "types", "docs"},
        )

    def test_julia(self):
        self.assertEqual(on(["interfaces/julia/src/Biyos.jl"]), {"julia"})
        self.assertEqual(on(["tools/julia/bindings.py"]), {"julia", "docs"})
        self.assertEqual(
            on(["examples/code/julia/jump.jl"]), {"julia", "docs"}
        )

    def test_workflow(self):
        self.assertEqual(on([".github/workflows/ci.yml"]), set(AREAS))

    def test_forced(self):
        self.assertEqual(on([], everything=True), set(AREAS))

    def test_readme(self):
        self.assertEqual(on(["README.md"]), set())


if __name__ == "__main__":
    unittest.main()
