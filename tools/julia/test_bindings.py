import io
import json
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

import bindings

HEADER = {
    "macros": {"BIYOS_OK": "0", "BIYOS_INF": "INFINITY"},
    "declarations": {
        "BIYOS_status": "typedef int BIYOS_status;",
        "BIYOS_env": "typedef struct BIYOS_env BIYOS_env;",
        "BIYOS_freeenv": "BIYOS_status BIYOS_freeenv(BIYOS_env *env);",
        "BIYOS_error": (
            "typedef struct BIYOS_error\n{\n    size_t size;\n} BIYOS_error;"
        ),
    },
}
MODULE = '''"""
Bindings to `biyos.h`: one function per entry point under its C name, one
constant per macro.
"""
module LibBiyos

using ..Biyos: libbiyos

const BIYOS_status = Cint
const BIYOS_env = Cvoid

struct BIYOS_error
    size::Csize_t
end

const BIYOS_OK = 0
const BIYOS_INF = Inf

function BIYOS_freeenv(env)
    return ccall(
        (:BIYOS_freeenv, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env},),
        env,
    )
end

end
'''


def generate(*mode):
    shown = io.StringIO()
    given = io.StringIO(json.dumps(HEADER))
    command = ["bindings.py", *map(str, mode)]
    with mock.patch("sys.argv", command), mock.patch("sys.stdin", given):
        with redirect_stdout(shown):
            status = bindings.main()
    return status, shown.getvalue()


class BindingTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.path = Path(self.tmp.name, "LibBiyos.jl")

    def tearDown(self):
        self.tmp.cleanup()

    def test_module(self):
        self.assertEqual(bindings.module(HEADER), MODULE)

    def test_missing(self):
        self.assertEqual(
            bindings.stale(self.path, MODULE), f"{self.path}: missing"
        )

    def test_current(self):
        self.path.write_text(MODULE)
        self.assertIsNone(bindings.stale(self.path, MODULE))

    def test_differs(self):
        self.path.write_text(MODULE.replace("Cint", "Int64"))
        self.assertIn("differs", bindings.stale(self.path, MODULE))

    def test_write_then_check(self):
        self.assertEqual(generate("--out", self.path), (0, ""))
        self.assertEqual(self.path.read_text(), MODULE)
        self.assertEqual(generate("--check", self.path), (0, ""))

    def test_check_fails(self):
        self.path.write_text(MODULE.replace("Cint", "Int64"))
        status, shown = generate("--check", self.path)
        self.assertEqual(status, 1)
        self.assertIn(str(self.path), shown)
