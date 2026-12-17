import subprocess
import tempfile
import unittest
from pathlib import Path

from components import SOURCES, check, described

CLI = (
    "cmake_minimum_required(VERSION 3.25)\n"
    "project(biyos_cli LANGUAGES CXX)\n"
    "find_package(biyos 0.1.0 EXACT CONFIG REQUIRED)\n"
    "add_executable(biyos src/main.cpp)\n"
    "target_link_libraries(biyos PRIVATE biyos::biyos)\n"
    "add_subdirectory(test)\n"
)
MAIN = '#include <biyos/biyos.h>\n#include "convert.hpp"\n'
LIBRARY = (
    "add_library(biyos_internal STATIC src/core/env.cpp)\n"
    "add_subdirectory(tests)\n"
)
PERF = "project(perf LANGUAGES CXX)\nfind_package(biyos)\n"
ROUTES = 'DOCS = (\n    "docs/*",\n    "library/include/*",\n)\n'


class ComponentTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        subprocess.run(["git", "init", "-q", str(self.root)], check=True)
        self.write(".gitignore", "/build*/\n")
        self.write("library/CMakeLists.txt", LIBRARY)
        self.write("library/tests/main.cpp", '#include "linalg/ldl.hpp"\n')
        self.write("cli/CMakeLists.txt", CLI)
        self.write("cli/test/CMakeLists.txt", "add_test(NAME help)\n")
        self.write("cli/src/main.cpp", MAIN)
        self.write("tools/ci/changes.py", ROUTES)
        self.write("bench/run.py", "import numpy\nnumpy.linalg.norm\n")

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, path, text):
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text)

    def problems(self, allowed=()):
        return [described(breach) for breach in check(self.root, allowed)]

    def test_clean(self):
        self.assertEqual(self.problems(), [])

    def test_target(self):
        self.write(
            "cli/CMakeLists.txt",
            CLI.replace("biyos::biyos", "biyos::biyos biyos_internal"),
        )
        self.assertEqual(
            self.problems(),
            ["cli/CMakeLists.txt:5: names the internal target"],
        )

    def test_include(self):
        self.write(
            "cli/src/main.cpp",
            MAIN.replace("convert.hpp", "library/src/core/env.hpp"),
        )
        self.assertEqual(
            self.problems(),
            [
                "cli/src/main.cpp:2: names the library sources",
                "cli/src/main.cpp:2: names the library folder",
            ],
        )

    def test_joined(self):
        self.write("tools/docs/page.py", 'text = (library / "src").name\n')
        self.assertEqual(
            self.problems(),
            ["tools/docs/page.py:1: names the library sources"],
        )

    def test_bench(self):
        self.write("tools/bench/run.py", 'LISTS = "library/bench/lists"\n')
        self.assertEqual(
            self.problems(),
            ["tools/bench/run.py:1: names the library bench"],
        )

    def test_nested(self):
        self.write("library/perf/CMakeLists.txt", PERF)
        self.write("library/perf/main.cpp", "int main() {}\n")
        self.assertEqual(
            self.problems(),
            ["library/perf: holds a project inside library"],
        )

    def test_nested_package(self):
        self.write("cli/extra/tests.cmake", "find_package(biyos)\n")
        self.assertEqual(
            self.problems(),
            ["cli/extra: holds a project inside cli"],
        )

    def test_nested_python(self):
        self.write("cli/wheel/pyproject.toml", "[project]\n")
        self.assertEqual(
            self.problems(),
            ["cli/wheel: holds a project inside cli"],
        )

    def test_nested_julia(self):
        self.write("cli/env/Project.toml", 'name = "Env"\n')
        self.assertEqual(
            self.problems(),
            ["cli/env: holds a project inside cli"],
        )

    def test_nested_link(self):
        self.write(
            "cli/test/CMakeLists.txt",
            "target_link_libraries(check PRIVATE biyos::biyos)\n",
        )
        self.assertEqual(self.problems(), [])

    def test_nested_interface(self):
        self.write("interfaces/r/DESCRIPTION", "Package: biyos\n")
        self.write("interfaces/r/bench/CMakeLists.txt", PERF)
        self.assertEqual(
            self.problems(),
            ["interfaces/r/bench: holds a project inside interfaces/r"],
        )

    def test_nested_wheel(self):
        self.write(
            "interfaces/python/CMakeLists.txt",
            "find_package(biyos)\nadd_library(core biyos::biyos)\n",
        )
        self.write("interfaces/python/bench/pyproject.toml", "[project]\n")
        self.assertEqual(
            self.problems(),
            [
                "interfaces/python/bench: "
                "holds a project inside interfaces/python"
            ],
        )

    def test_named_folder(self):
        self.write("examples/CMakeLists.txt", "add_executable(model m.c)\n")
        self.write("examples/code/cli/solve.sh", "biyos model.mps\n")
        self.write("library/bench/main.cpp", "int main() {}\n")
        self.assertEqual(self.problems(), [])

    def test_tools_folder(self):
        self.write("tools/bench/run.py", "import json\n")
        self.write("tools/bench/CMakeLists.txt", PERF)
        self.write("docs/interfaces/python.qmd", "# Python\n")
        self.assertEqual(self.problems(), [])

    def test_build(self):
        self.write("examples/run.py", 'TOOL = "build/cli/biyos"\n')
        self.assertEqual(
            self.problems(),
            ["examples/run.py:1: names a build tree"],
        )

    def test_dots(self):
        self.write("docs/_quarto.yml", "source: ../../library/include\n")
        self.assertEqual(
            self.problems(),
            ["docs/_quarto.yml:1: walks up through ../.."],
        )

    def test_parents(self):
        self.write("tools/docs/page.py", "ROOT = HERE.parents[2]\n")
        self.assertEqual(
            self.problems(),
            ["tools/docs/page.py:1: walks up through parents[N]"],
        )

    def test_parent_parent(self):
        self.write("tools/docs/page.py", "ROOT = HERE.parent.parent\n")
        self.assertEqual(
            self.problems(),
            ["tools/docs/page.py:1: walks up through .parent.parent"],
        )

    def test_library_folder(self):
        self.write("cli/src/paths.cpp", 'auto kHeaders = "library/include";\n')
        self.assertEqual(
            self.problems(),
            ["cli/src/paths.cpp:1: names the library folder"],
        )

    def test_julia_library(self):
        self.write("interfaces/julia/Project.toml", 'name = "Biyos"\n')
        self.write(
            "interfaces/julia/src/Biyos.jl",
            'const root = "library/include"\n',
        )
        self.assertEqual(
            self.problems(),
            ["interfaces/julia/src/Biyos.jl:1: names the library folder"],
        )

    def test_library_from_docs(self):
        self.write("docs/_quarto.yml", "headers: ../library/include/biyos\n")
        self.assertEqual(self.problems(), [])

    def test_reach(self):
        self.write("examples/CMakeLists.txt", "add_executable(model m.c)\n")
        self.write("cli/test/run.py", 'MODELS = "../examples/code"\n')
        self.assertEqual(
            self.problems(),
            ["cli/test/run.py:1: reaches into another component"],
        )

    def test_own_reach(self):
        self.write("examples/CMakeLists.txt", "add_executable(model m.c)\n")
        self.write("cli/test/run.py", 'MAIN = "../src/main.cpp"\n')
        self.assertEqual(self.problems(), [])

    def test_package(self):
        self.write("cli/CMakeLists.txt", CLI.replace("find_package", "#"))
        self.assertEqual(
            self.problems(),
            ["cli/CMakeLists.txt: links biyos:: without find_package(biyos)"],
        )

    def test_capital_package(self):
        self.write("cli/CMakeLists.txt", CLI.replace("find_", "FIND_"))
        self.assertEqual(self.problems(), [])

    def test_unlinked(self):
        self.write("examples/CMakeLists.txt", "add_executable(model m.c)\n")
        self.assertEqual(self.problems(), [])

    def test_subdirectory(self):
        self.write(
            "cli/test/CMakeLists.txt",
            "add_subdirectory(../../examples/test examples)\n",
        )
        self.assertEqual(
            self.problems(),
            [
                "cli/test/CMakeLists.txt: adds ../../examples/test, "
                "outside cli",
                "cli/test/CMakeLists.txt:1: walks up through ../..",
            ],
        )

    def test_capital_subdirectory(self):
        self.write(
            "cli/test/CMakeLists.txt", "ADD_SUBDIRECTORY(../../ex ex)\n"
        )
        self.assertEqual(
            self.problems(),
            [
                "cli/test/CMakeLists.txt: adds ../../ex, outside cli",
                "cli/test/CMakeLists.txt:1: walks up through ../..",
            ],
        )

    def test_cmake_file(self):
        self.write("cli/tests.cmake", "add_subdirectory(../examples ex)\n")
        self.assertEqual(
            self.problems(),
            ["cli/tests.cmake: adds ../examples, outside cli"],
        )

    def test_inner(self):
        self.write("cli/test/CMakeLists.txt", "add_subdirectory(../src)\n")
        self.assertEqual(self.problems(), [])

    def test_parent(self):
        self.write("cli/test/CMakeLists.txt", "add_subdirectory(.. top)\n")
        self.assertEqual(self.problems(), [])

    def test_variable(self):
        self.write(
            "cli/test/CMakeLists.txt",
            "add_subdirectory(${BIYOS_SOURCES} library)\n",
        )
        self.assertEqual(
            self.problems(),
            ["cli/test/CMakeLists.txt: adds ${BIYOS_SOURCES}, outside cli"],
        )

    def test_interface(self):
        self.write(
            "interfaces/python/CMakeLists.txt",
            "target_link_libraries(core PRIVATE biyos::biyos)\n",
        )
        self.assertEqual(
            self.problems(),
            [
                "interfaces/python/CMakeLists.txt: "
                "links biyos:: without find_package(biyos)"
            ],
        )

    def test_route(self):
        self.write(
            "tools/ci/changes.py",
            ROUTES.replace("docs/*", "library/src/core/options/*"),
        )
        self.assertEqual(
            self.problems(),
            [
                "tools/ci/changes.py:2: "
                "routes a job on part of a library folder"
            ],
        )

    def test_whole_folder(self):
        self.write(
            "tools/ci/changes.py", ROUTES.replace("docs/*", "library/src/*")
        )
        self.assertEqual(self.problems(), [])

    def test_drivers(self):
        self.write(".github/workflows/ci.yml", "run: tidy library/src\n")
        self.write("tools/ci/layers.py", 'SOURCES = "library/src"\n')
        self.assertEqual(self.problems(), [])

    def test_ignored(self):
        self.write("build/cli/CMakeCache.txt", "biyos_internal\n")
        self.assertEqual(self.problems(), [])

    def test_unicode(self):
        self.write("docs/café.qmd", "biyos_internal\n")
        self.assertEqual(
            self.problems(),
            ["docs/café.qmd:1: names the internal target"],
        )

    def test_binary(self):
        target = self.root / "docs/logo.png"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(b"\xff\xfe biyos_internal\n")
        self.assertEqual(self.problems(), [])

    def test_deleted(self):
        self.write("cli/src/old.cpp", "int old;\n")
        command = ["git", "-C", str(self.root), "add", "cli/src/old.cpp"]
        subprocess.run(command, check=True)
        (self.root / "cli/src/old.cpp").unlink()
        self.assertEqual(self.problems(), [])

    def test_allowed(self):
        self.write("bench/run.py", 'SOURCES = "library/src"\n')
        allowed = {("bench/run.py", SOURCES): "known"}
        self.assertEqual(self.problems(allowed), [])

    def test_other_message(self):
        self.write("bench/run.py", '"library/src"\n"build/cli/biyos"\n')
        self.assertEqual(
            self.problems({("bench/run.py", SOURCES): "known"}),
            ["bench/run.py:2: names a build tree"],
        )

    def test_stale(self):
        self.assertEqual(
            self.problems({("bench/run.py", SOURCES): "known"}),
            ["bench/run.py: allowed, but no longer names the library sources"],
        )


if __name__ == "__main__":
    unittest.main()
