import unittest

import translate

STRUCT = """typedef struct BIYOS_table
{
    size_t size;
    const char *msg;
    int (*solve)(BIYOS_index nrhs,
                 BIYOS_real *rhs,
                 void *inst);
} BIYOS_table;"""
WRAPPED = """BIYOS_status BIYOS_getrg(const BIYOS_model *mdl,
                         BIYOS_index beg,
                         BIYOS_index end,
                         const char **name);"""
RANGE = """function BIYOS_getrg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end"""
SINGLE = """function BIYOS_freeenv(env)
    return ccall(
        (:BIYOS_freeenv, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env},),
        env,
    )
end"""
EMPTY = """function BIYOS_now()
    return ccall(
        (:BIYOS_now, libbiyos),
        Cdouble,
        (),
    )
end"""


class TranslateTest(unittest.TestCase):
    def test_types(self):
        cases = {
            "BIYOS_index": "BIYOS_index",
            "const BIYOS_model *": "Ptr{BIYOS_model}",
            "BIYOS_env **": "Ptr{Ptr{BIYOS_env}}",
            "void **": "Ptr{Ptr{Cvoid}}",
            "size_t *": "Ptr{Csize_t}",
            "uint64_t": "UInt64",
            "char *": "Ptr{Cchar}",
            "const char *": "Cstring",
            "const char **": "Ptr{Cstring}",
            "const char *const *": "Ptr{Cstring}",
        }
        for c_type, julia in cases.items():
            self.assertEqual(translate.julia_type(c_type), julia, c_type)

    def test_unknown_type(self):
        with self.assertRaisesRegex(ValueError, "float"):
            translate.julia_type("float *")

    def test_macros(self):
        cases = {
            "0": "const BIYOS_X = 0",
            "(-400)": "const BIYOS_X = -400",
            "INFINITY": "const BIYOS_X = Inf",
            "(UINT64_C(1) << 3)": "const BIYOS_X = UInt64(1) << 3",
        }
        for text, julia in cases.items():
            self.assertEqual(translate.macro("BIYOS_X", text), julia, text)

    def test_unknown_macro(self):
        with self.assertRaisesRegex(ValueError, "BIYOS_X 1.5"):
            translate.macro("BIYOS_X", "1.5")

    def test_aliases(self):
        cases = {
            "typedef int BIYOS_status;": "const BIYOS_status = Cint",
            "typedef struct BIYOS_env BIYOS_env;": "const BIYOS_env = Cvoid",
            "typedef void (*BIYOS_hook)(const BIYOS_event *evt, void *data);": (
                "const BIYOS_hook = Ptr{Cvoid}"
            ),
        }
        for text, julia in cases.items():
            name = julia.split()[1]
            self.assertEqual(translate.alias(name, text), julia, text)

    def test_structure(self):
        self.assertEqual(
            translate.structure("BIYOS_table", STRUCT).split("\n"),
            [
                "struct BIYOS_table",
                "    size::Csize_t",
                "    msg::Cstring",
                "    solve::Ptr{Cvoid}",
                "end",
            ],
        )

    def test_function(self):
        self.assertEqual(translate.function("BIYOS_getrg", WRAPPED), RANGE)

    def test_single(self):
        text = "BIYOS_status BIYOS_freeenv(BIYOS_env *env);"
        self.assertEqual(translate.function("BIYOS_freeenv", text), SINGLE)

    def test_empty(self):
        text = "double BIYOS_now(void);"
        self.assertEqual(translate.function("BIYOS_now", text), EMPTY)
