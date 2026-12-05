import bz2
import contextlib
import gzip
import hashlib
import io
import json
import os
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

from run import (
    CHECKS,
    Instance,
    arguments,
    generated,
    parse_list,
    run,
    stale,
    stamp_of,
)

TOOL = """
import os
import signal
import sys
import time

text = open(sys.argv[1]).read()
if text == "sleep":
    time.sleep(60)
if text == "crash":
    os.kill(os.getpid(), signal.SIGKILL)
if text in ("fixed", "nl", "cbf") and sys.argv[3:] != [text]:
    sys.stderr.write("bad file 'source': line 1\\n")
    sys.exit(2)
if text == "broken":
    sys.stderr.write("bad file 'source': line 3\\n")
    sys.exit(2)
print("read 0.5")
if text == "unwritable":
    print("name 'DEDO3 1R' cannot be written")
    sys.exit(3)
print("write 0.25")
print("reread 0.125")
if text == "differs":
    print("function 0: term count 3 against 5")
    sys.exit(1)
"""
DERIVS = """
import sys

text = open(sys.argv[1]).read()
if sys.argv[2:] not in ([], ["nl"]):
    sys.exit(4)
if text == "broken":
    sys.stderr.write("bad file 'source': line 3\\n")
    sys.exit(2)
print("read 0.5")
print("eval 0.25")
if text == "disagree":
    print("1 faults: hess 47 -1908 against -1910")
    sys.exit(1)
"""
LINALG = """
import sys

spec = sys.argv[1].startswith("grid:")
text = "solved" if spec else open(sys.argv[1]).read()
if text == "broken":
    sys.stderr.write("bad file 'source': line 3: has '9' outside 1 to 2\\n")
    sys.exit(2)
print("size 3")
print("analyse 0.5")
print("factor 0.25")
print("refactor 0.125")
if text == "singular":
    print("zero 1")
    print("singular with 1 zero pivots")
    sys.exit(4)
print("solve 0.0625")
print("positive 2")
print("claim exact")
print("backward 1e-16")
if text == "mismatch":
    print("inertia 2 1 0 against 1 2 0")
    sys.exit(3)
if text == "inaccurate":
    print("backward 0.001 above 1e-08")
    sys.exit(1)
"""
TOOLS = {"roundtrip": TOOL, "derivs": DERIVS, "linalg": LINALG}
STAMP = {"commit": "0123abcd", "machine": {"host": "test"}}
LIMIT = 30.0
AFIRO = "https://example.org/afiro.mps.gz"
ADLITTLE = "https://example.org/adlittle.mps.gz"


def sha256_of(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class RunTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.cache = self.root / "cache"
        self.cache.mkdir()
        self.record = self.root / "record.jsonl"

    def tearDown(self):
        self.tmp.cleanup()

    def file_of(self, name):
        return self.root / "served" / name

    def served(self, name, text, packed=True, form=""):
        path = self.file_of(f"{name}.mps.gz" if packed else f"{name}.mps")
        path.parent.mkdir(exist_ok=True)
        data = text.encode()
        path.write_bytes(gzip.compress(data) if packed else data)
        url = path.as_uri()
        return Instance("netlib", name, url, sha256_of(path), form)

    def archived(self, name, members):
        path = self.file_of(f"{name}.tar.gz")
        path.parent.mkdir(exist_ok=True)
        with tarfile.open(path, "w:gz") as archive:
            for member, text in members.items():
                info = tarfile.TarInfo(member)
                data = text.encode()
                info.size = len(data)
                archive.addfile(info, io.BytesIO(data))
        return Instance("kkt", name, path.as_uri(), sha256_of(path))

    def bzipped(self, name, text):
        path = self.file_of(f"{name}.mps.bz2")
        path.parent.mkdir(exist_ok=True)
        path.write_bytes(bz2.compress(text.encode()))
        return Instance("netlib", name, path.as_uri(), sha256_of(path))

    def records(self, *instances, limit=LIMIT, check="roundtrip"):
        tool = [sys.executable, "-I", "-c", TOOLS[check]]
        chosen = CHECKS[check]
        with contextlib.redirect_stdout(io.StringIO()):
            run(instances, self.cache, tool, chosen, self.record, limit, STAMP)
        lines = self.record.read_text().splitlines()
        return [json.loads(line) for line in lines]

    def outcome(self, text, limit=LIMIT, check="roundtrip"):
        served = self.served("afiro", text)
        return self.records(served, limit=limit, check=check)[-1]

    def cached(self):
        return list((self.cache / "netlib").iterdir())

    def test_list(self):
        path = self.root / "netlib.txt"
        path.write_text(
            f"# netlib LP\n\nafiro {AFIRO} 00ff\n"
            f"  adlittle {ADLITTLE} 11ee fixed \n"
        )
        self.assertEqual(
            parse_list(path),
            [
                Instance("netlib", "afiro", AFIRO, "00ff"),
                Instance("netlib", "adlittle", ADLITTLE, "11ee", "fixed"),
            ],
        )

    def test_short_line(self):
        path = self.root / "netlib.txt"
        path.write_text(f"# netlib LP\nafiro {AFIRO}\n")
        with self.assertRaisesRegex(ValueError, "netlib.txt:2:"):
            parse_list(path)

    def test_bad_form(self):
        path = self.root / "netlib.txt"
        path.write_text(f"afiro {AFIRO} 00ff free\n")
        with self.assertRaisesRegex(ValueError, "netlib.txt:1:"):
            parse_list(path)

    def test_fixed(self):
        fixed = self.served("afiro", "fixed", form="fixed")
        self.assertEqual(self.records(fixed)[-1]["outcome"], "same")
        self.assertEqual(self.outcome("fixed")["outcome"], "error")

    def test_nl(self):
        nl = self.served("afiro", "nl", form="nl")
        self.assertEqual(self.records(nl)[-1]["outcome"], "same")
        self.assertEqual(self.outcome("nl")["outcome"], "error")

    def test_cbf(self):
        cbf = self.served("afiro", "cbf", form="cbf")
        self.assertEqual(self.records(cbf)[-1]["outcome"], "same")
        self.assertEqual(self.outcome("cbf")["outcome"], "error")

    def test_same(self):
        entry = self.outcome("same")
        self.assertEqual(entry["library"], "netlib")
        self.assertEqual(entry["instance"], "afiro")
        self.assertEqual(entry["outcome"], "same")
        self.assertEqual(entry["detail"], "")
        self.assertEqual(entry["commit"], STAMP["commit"])
        self.assertEqual(entry["machine"], STAMP["machine"])
        times = entry["times"]
        phases = (times["read"], times["write"], times["reread"])
        self.assertEqual(phases, (0.5, 0.25, 0.125))
        self.assertIn("wall", times)

    def test_differs(self):
        entry = self.outcome("differs")
        self.assertEqual(entry["outcome"], "differs")
        self.assertEqual(entry["detail"], "function 0: term count 3 against 5")

    def test_unwritable(self):
        entry = self.outcome("unwritable")
        self.assertEqual(entry["outcome"], "unwritable")
        self.assertEqual(entry["detail"], "name 'DEDO3 1R' cannot be written")
        self.assertEqual(entry["times"]["read"], 0.5)
        self.assertNotIn("write", entry["times"])

    def test_error(self):
        entry = self.outcome("broken")
        self.assertEqual(entry["outcome"], "error")
        self.assertEqual(entry["detail"], "exit 2: bad file 'source': line 3")

    def test_crash(self):
        entry = self.outcome("crash")
        self.assertEqual(entry["outcome"], "crash")
        self.assertEqual(entry["detail"], "exit -9")
        self.assertEqual(list(entry["times"]), ["wall"])

    def test_timeout(self):
        entry = self.outcome("sleep", limit=0.5)
        self.assertEqual(entry["outcome"], "timeout")

    def test_agree(self):
        entry = self.outcome("agree", check="derivs")
        self.assertEqual(entry["outcome"], "agree")
        self.assertEqual(entry["detail"], "")
        times = entry["times"]
        self.assertEqual((times["read"], times["eval"]), (0.5, 0.25))

    def test_disagree(self):
        entry = self.outcome("disagree", check="derivs")
        self.assertEqual(entry["outcome"], "disagree")
        detail = "1 faults: hess 47 -1908 against -1910"
        self.assertEqual(entry["detail"], detail)

    def test_derivs_error(self):
        entry = self.outcome("broken", check="derivs")
        self.assertEqual(entry["outcome"], "error")
        self.assertEqual(entry["detail"], "exit 2: bad file 'source': line 3")

    def test_derivs_form(self):
        nl = self.served("afiro", "nl", form="nl")
        entry = self.records(nl, check="derivs")[-1]
        self.assertEqual(entry["outcome"], "agree")

    def test_solved(self):
        entry = self.outcome("solved", check="linalg")
        self.assertEqual(entry["outcome"], "solved")
        self.assertEqual(entry["detail"], "")
        times = entry["times"]
        phases = ("analyse", "factor", "refactor", "solve")
        self.assertEqual(
            tuple(times[phase] for phase in phases), (0.5, 0.25, 0.125, 0.0625)
        )
        figures = entry["figures"]
        self.assertEqual(figures["size"], 3.0)
        self.assertEqual(figures["positive"], 2.0)
        self.assertEqual(figures["claim"], "exact")
        self.assertEqual(figures["backward"], 1e-16)

    def test_inertia(self):
        entry = self.outcome("mismatch", check="linalg")
        self.assertEqual(entry["outcome"], "mismatch")
        self.assertEqual(entry["detail"], "inertia 2 1 0 against 1 2 0")
        self.assertEqual(entry["figures"]["positive"], 2.0)

    def test_inaccurate(self):
        entry = self.outcome("inaccurate", check="linalg")
        self.assertEqual(entry["outcome"], "inaccurate")
        self.assertEqual(entry["detail"], "backward 0.001 above 1e-08")
        self.assertEqual(entry["figures"]["backward"], 1e-16)

    def test_singular(self):
        entry = self.outcome("singular", check="linalg")
        self.assertEqual(entry["outcome"], "singular")
        self.assertEqual(entry["detail"], "singular with 1 zero pivots")
        self.assertNotIn("solve", entry["times"])
        self.assertEqual(entry["figures"]["zero"], 1.0)

    def test_linalg_error(self):
        entry = self.outcome("broken", check="linalg")
        self.assertEqual(entry["outcome"], "error")
        self.assertIn("line 3", entry["detail"])
        self.assertEqual(entry["figures"], {})

    def test_generated(self):
        spec = generated(["grid:3:2"])
        self.assertEqual(spec, [Instance("generated", "grid:3:2", "", "")])
        entry = self.records(*spec, check="linalg")[-1]
        self.assertEqual(entry["library"], "generated")
        self.assertEqual(entry["instance"], "grid:3:2")
        self.assertEqual(entry["outcome"], "solved")
        self.assertEqual(list(self.cache.iterdir()), [])

    def test_nothing(self):
        argv = ["--cache", "c", "--tool", "t", "--record", "r"]
        argv += ["--repository", "."]
        with contextlib.redirect_stderr(io.StringIO()) as error:
            with self.assertRaises(SystemExit) as raised:
                arguments(argv)
        self.assertEqual(raised.exception.code, 2)
        self.assertIn("needs --lists or --generate", error.getvalue())

    def test_archive(self):
        members = {"qp/qp_b.mtx": "broken", "qp/qp.mtx": "solved"}
        archive = self.archived("qp", members)
        entry = self.records(archive, check="linalg")[-1]
        self.assertEqual(entry["outcome"], "solved")

    def test_archive_without_matrix(self):
        archive = self.archived("qp", {"../qp.mtx": "solved"})
        entry = self.records(archive, check="linalg")[-1]
        self.assertEqual(entry["outcome"], "refused")
        self.assertIn("qp/qp.mtx", entry["detail"])

    def test_archive_link(self):
        path = self.file_of("qp.tar.gz")
        path.parent.mkdir(exist_ok=True)
        with tarfile.open(path, "w:gz") as archive:
            link = tarfile.TarInfo("qp/qp.mtx")
            link.type = tarfile.SYMTYPE
            link.linkname = "/etc/passwd"
            archive.addfile(link)
        served = Instance("kkt", "qp", path.as_uri(), sha256_of(path))
        entry = self.records(served, check="linalg")[-1]
        self.assertEqual(entry["outcome"], "refused")

    def test_broken_archive(self):
        archive = self.archived("qp", {"qp/qp.mtx": "solved"})
        path = self.file_of("qp.tar.gz")
        path.write_bytes(path.read_bytes()[:-30])
        broken = Instance("kkt", "qp", archive.url, sha256_of(path))
        entry = self.records(broken, check="linalg")[-1]
        self.assertEqual(entry["outcome"], "refused")

    def test_no_figures(self):
        self.assertEqual(self.outcome("same")["figures"], {})

    def test_mismatch(self):
        served = self.served("afiro", "same")
        wrong = Instance("netlib", "afiro", served.url, "0" * 64)
        entry = self.records(wrong)[-1]
        self.assertEqual(entry["outcome"], "refused")
        self.assertIn(served.sha256, entry["detail"])
        self.assertEqual(self.cached(), [])

    def test_missing(self):
        served = self.served("afiro", "same")
        self.file_of("afiro.mps.gz").unlink()
        self.assertEqual(self.records(served)[-1]["outcome"], "refused")
        self.assertEqual(self.cached(), [])

    def test_broken_gzip(self):
        served = self.served("afiro", "same")
        path = self.file_of("afiro.mps.gz")
        path.write_bytes(path.read_bytes()[:-8])
        broken = Instance("netlib", "afiro", served.url, sha256_of(path))
        self.assertEqual(self.records(broken)[-1]["outcome"], "refused")

    def test_bzip2(self):
        served = self.bzipped("afiro", "same")
        self.assertEqual(self.records(served)[-1]["outcome"], "same")

    def test_broken_bzip2(self):
        served = self.bzipped("afiro", "same")
        path = self.file_of("afiro.mps.bz2")
        path.write_bytes(path.read_bytes()[:-8])
        broken = Instance("netlib", "afiro", served.url, sha256_of(path))
        self.assertEqual(self.records(broken)[-1]["outcome"], "refused")

    def test_plain(self):
        served = self.served("afiro", "same", packed=False)
        self.assertEqual(self.records(served)[-1]["outcome"], "same")

    def test_cached(self):
        served = self.served("afiro", "same")
        self.records(served)
        self.file_of("afiro.mps.gz").unlink()
        entries = self.records(served)
        outcomes = [entry["outcome"] for entry in entries]
        self.assertEqual(outcomes, ["same", "same"])

    def test_stamp(self):
        tool = ["linalg", "la_ldl=multifrontal"]
        stamp = stamp_of(self.root, tool)
        self.assertEqual(stamp["tool"], tool)

    def test_old_tool(self):
        tool = self.root / "tool"
        tool.write_text("")
        tool.chmod(0o755)
        os.utime(tool, (1000, 1000))
        self.assertIn("built before", stale(str(tool), 2000))
        self.assertIsNone(stale(str(tool), 500))
        self.assertIsNone(stale(str(tool), None))

    def test_no_tool(self):
        missing = str(self.root / "missing")
        self.assertIn("no such tool", stale(missing, None))

    def test_stale(self):
        served = self.served("afiro", "same")
        stale = self.cache / "netlib" / "afiro.mps.gz"
        stale.parent.mkdir()
        stale.write_bytes(b"stale")
        self.assertEqual(self.records(served)[-1]["outcome"], "same")
        self.assertEqual(sha256_of(stale), served.sha256)

    def test_crash_continues(self):
        crash = self.served("crash", "crash")
        same = self.served("same", "same")
        entries = self.records(crash, same)
        outcomes = [(entry["instance"], entry["outcome"]) for entry in entries]
        self.assertEqual(outcomes, [("crash", "crash"), ("same", "same")])


if __name__ == "__main__":
    unittest.main()
