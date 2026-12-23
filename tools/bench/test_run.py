import bz2
import contextlib
import gzip
import hashlib
import io
import json
import math
import os
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

from run import (
    Instance,
    arguments,
    last_line,
    generated,
    listed_in,
    names_in,
    parse_list,
    run,
    stale,
    stamp_of,
)

SAME = {
    "outcome": "same",
    "times": {"read": 0.5},
    "figures": {},
    "detail": "",
}
TOOL = f"""
import json
import os
import signal
import sys
import time

SAME = {json.dumps(SAME)!r}
FORMS = ("fixed", "nl", "cbf")
flag, scratch, source, *form = sys.argv[1:]
generated = source.startswith("grid:")
text = SAME if generated else open(source, encoding="utf-8").read()
if flag != "--scratch" or not os.path.isdir(scratch):
    sys.exit(4)
if text == "sleep":
    time.sleep(60)
if text == "crash":
    os.kill(os.getpid(), signal.SIGKILL)
if text == "killed":
    print(SAME, flush=True)
    os.kill(os.getpid(), signal.SIGKILL)
if text in FORMS and form != [text]:
    sys.stderr.write("bad file 'source': line 1\\n")
    sys.exit(2)
if text == "broken":
    sys.stderr.write("bad file 'source': line 3\\n")
    sys.exit(2)
if text == "scratch":
    text = "late" if os.listdir(scratch) else SAME
    open(os.path.join(scratch, "written"), "w").close()
print("read 0.5")
if text in ("same", *FORMS):
    print(SAME)
elif text == "late":
    print(SAME)
    print("done")
elif text == "optimum":
    print(json.dumps({{**json.loads(SAME), "detail": " ".join(form)}}))
elif text == "crlf":
    print(SAME, end="\\r\\n")
elif text != "silent":
    print(text)
"""
STAMP = {"commit": "0123abcd", "machine": {"host": "test"}}
LIMIT = 30.0
AFIRO = "https://example.org/afiro.mps.gz"
ADLITTLE = "https://example.org/adlittle.mps.gz"
ZIP_RECORD = b"PK\x01\x02"
ZIP_FLAGS = 8
ZIP_METHOD = 10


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

    def served(self, name, text, packed=True, form="", optimum=""):
        path = self.file_of(f"{name}.mps.gz" if packed else f"{name}.mps")
        path.parent.mkdir(exist_ok=True)
        data = text.encode()
        path.write_bytes(gzip.compress(data) if packed else data)
        url = path.as_uri()
        return Instance("netlib", name, url, sha256_of(path), form, optimum)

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

    def zipped(self, members):
        path = self.file_of("QPDATA.ZIP")
        path.parent.mkdir(exist_ok=True)
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as archive:
            for member, text in members.items():
                archive.writestr(member, text)
        return path

    def zip_member(self, path, member):
        sha256 = sha256_of(path)
        return Instance("qp", "qp", path.as_uri(), sha256, member=member)

    def bzipped(self, name, text):
        path = self.file_of(f"{name}.mps.bz2")
        path.parent.mkdir(exist_ok=True)
        path.write_bytes(bz2.compress(text.encode()))
        return Instance("netlib", name, path.as_uri(), sha256_of(path))

    def records(self, *instances, limit=LIMIT):
        tool = [sys.executable, "-I", "-c", TOOL]
        with contextlib.redirect_stdout(io.StringIO()):
            run(instances, self.cache, tool, self.record, limit, STAMP)
        lines = self.record.read_text().splitlines()
        return [json.loads(line) for line in lines]

    def outcome(self, text, limit=LIMIT):
        served = self.served("afiro", text)
        return self.records(served, limit=limit)[-1]

    def recorded(self, **fields):
        return self.outcome(json.dumps({**SAME, **fields}))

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

    def test_optimum(self):
        path = self.root / "netlib.txt"
        path.write_text(
            f"afiro {AFIRO} 00ff opt=-464.75314\n"
            f"adlittle {ADLITTLE} 11ee fixed opt=2.2549496316e+05\n"
            f"afiro {AFIRO} 00ff\n"
        )
        self.assertEqual(
            parse_list(path),
            [
                Instance("netlib", "afiro", AFIRO, "00ff", "", "-464.75314"),
                Instance(
                    "netlib",
                    "adlittle",
                    ADLITTLE,
                    "11ee",
                    "fixed",
                    "2.2549496316e+05",
                ),
                Instance("netlib", "afiro", AFIRO, "00ff"),
            ],
        )

    def test_bad_optimum(self):
        lines = {
            "word": f"afiro {AFIRO} 00ff opt=low",
            "empty": f"afiro {AFIRO} 00ff opt=",
            "infinite": f"afiro {AFIRO} 00ff opt=inf",
            "plus": f"afiro {AFIRO} 00ff opt=+1",
            "early": f"afiro {AFIRO} 00ff opt=1 fixed",
            "twice": f"afiro {AFIRO} 00ff opt=1 opt=2",
            "short": f"afiro {AFIRO} opt=1",
        }
        path = self.root / "netlib.txt"
        for name, line in lines.items():
            with self.subTest(name):
                path.write_text(f"# netlib LP\n{line}\n")
                with self.assertRaisesRegex(ValueError, "netlib.txt:2:"):
                    parse_list(path)

    def test_optimum_passed(self):
        alone = self.served("alone", "optimum", optimum="-1.5")
        fixed = self.served("fixed", "optimum", form="fixed", optimum="2")
        plain = self.served("plain", "optimum")
        entries = self.records(alone, fixed, plain)
        details = [entry["detail"] for entry in entries]
        self.assertEqual(details, ["--optimum -1.5", "fixed --optimum 2", ""])

    def test_only_file(self):
        path = self.root / "minlplib-nlp.txt"
        path.write_text("# continuous\n\nalan\n  ex1 \n")
        self.assertEqual(names_in(path), ["alan", "ex1"])
        instances = [Instance("minlplib", name, "", "") for name in "ab"]
        path.write_text("b\na\n")
        self.assertEqual(listed_in(path, instances), ["b", "a"])

    def test_bad_only_file(self):
        lines = {
            "fields": ("# continuous\nalan nl\n", "nlp.txt:2:"),
            "empty": ("# continuous\n", "nlp.txt: no name"),
        }
        path = self.root / "nlp.txt"
        for name, (text, message) in lines.items():
            with self.subTest(name):
                path.write_text(text)
                with self.assertRaisesRegex(ValueError, message):
                    names_in(path)

    def test_unknown_name(self):
        path = self.root / "nlp.txt"
        path.write_text("a\nz\ny\n")
        instances = [Instance("minlplib", "a", "", "")]
        with self.assertRaisesRegex(ValueError, "in no list: z y"):
            listed_in(path, instances)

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

    def test_record(self):
        entry = self.recorded(
            outcome="solved",
            times={"factor": 0.25, "solve": 0.125},
            figures={"size": 3, "backward": 1e-16, "claim": "exact"},
        )
        self.assertEqual(entry["library"], "netlib")
        self.assertEqual(entry["instance"], "afiro")
        self.assertEqual(entry["outcome"], "solved")
        self.assertEqual(entry["detail"], "")
        self.assertEqual(entry["commit"], STAMP["commit"])
        self.assertEqual(entry["machine"], STAMP["machine"])
        times = entry["times"]
        self.assertEqual((times["factor"], times["solve"]), (0.25, 0.125))
        self.assertIn("wall", times)
        figures = {"size": 3, "backward": 1e-16, "claim": "exact"}
        self.assertEqual(entry["figures"], figures)

    def test_detail(self):
        detail = "function 0: term count 3 against 5"
        entry = self.recorded(outcome="differs", detail=detail)
        self.assertEqual(entry["outcome"], "differs")
        self.assertEqual(entry["detail"], detail)

    def test_no_record(self):
        entry = self.outcome("silent")
        self.assertEqual(entry["outcome"], "error")
        self.assertEqual(entry["detail"], "exit 0: no record")
        self.assertEqual(list(entry["times"]), ["wall"])

    def test_garbled(self):
        self.assertEqual(self.outcome('{"outcome": ')["outcome"], "error")

    def test_late(self):
        self.assertEqual(self.outcome("late")["outcome"], "error")

    def test_bad_record(self):
        cases = {
            "missing": {"outcome": "same", "times": {}, "figures": {}},
            "extra": {**SAME, "wall": 1.0},
            "outcome": {**SAME, "outcome": 0},
            "times": {**SAME, "times": []},
            "seconds": {**SAME, "times": {"read": "0.5"}},
            "flag": {**SAME, "times": {"read": True}},
            "negative": {**SAME, "times": {"read": -0.5}},
            "infinite": {**SAME, "times": {"read": math.inf}},
            "nan": {**SAME, "times": {"read": math.nan}},
            "wall": {**SAME, "times": {"wall": 0.5}},
            "figures": {**SAME, "figures": None},
            "true": {**SAME, "figures": {"size": True}},
            "null": {**SAME, "figures": {"size": None}},
            "array": {**SAME, "figures": {"size": [3]}},
            "object": {**SAME, "figures": {"size": {"rows": 3}}},
            "detail": {**SAME, "detail": 1},
            "list": [SAME],
        }
        for name, found in cases.items():
            with self.subTest(name):
                entry = self.outcome(json.dumps(found))
                self.assertEqual(entry["outcome"], "error")
                self.assertEqual(entry["detail"], "exit 0: no record")

    def test_non_finite_figure(self):
        figures = {"backward": math.nan, "growth": math.inf}
        entry = self.recorded(figures=figures)
        self.assertEqual(entry["outcome"], "same")
        self.assertTrue(math.isnan(entry["figures"]["backward"]))
        self.assertEqual(entry["figures"]["growth"], math.inf)

    def test_killed(self):
        entry = self.outcome("killed")
        self.assertEqual(entry["outcome"], "error")
        detail = "exit -9: killed after its record"
        self.assertEqual(entry["detail"], detail)

    def test_last_line(self):
        record = json.dumps(SAME)
        self.assertEqual(last_line(f"read 0.5\r\n{record}\r\n"), record)
        separated = json.dumps({**SAME, "detail": "a\u2028b\x85c"})
        self.assertEqual(last_line(f"read 0.5\n{separated}\n"), separated)
        self.assertEqual(last_line(""), "")

    def test_separators(self):
        detail = "a\u2028b\u2029c\x85d"
        record = json.dumps({**SAME, "detail": detail}, ensure_ascii=False)
        entry = self.outcome(record)
        self.assertEqual(entry["outcome"], "same")
        self.assertEqual(entry["detail"], detail)

    def test_crlf(self):
        self.assertEqual(self.outcome("crlf")["outcome"], "same")

    def test_error(self):
        entry = self.outcome("broken")
        self.assertEqual(entry["outcome"], "error")
        self.assertEqual(entry["detail"], "exit 2: bad file 'source': line 3")

    def test_crash(self):
        entry = self.outcome("crash")
        self.assertEqual(entry["outcome"], "error")
        self.assertEqual(entry["detail"], "exit -9: no record")
        self.assertEqual(list(entry["times"]), ["wall"])

    def test_timeout(self):
        entry = self.outcome("sleep", limit=0.5)
        self.assertEqual(entry["outcome"], "timeout")
        self.assertEqual(entry["times"], {"wall": 0.5})

    def test_scratch(self):
        first = self.served("first", "scratch")
        second = self.served("second", "scratch")
        entries = self.records(first, second)
        outcomes = [entry["outcome"] for entry in entries]
        self.assertEqual(outcomes, ["same", "same"])
        self.assertEqual(list(self.cache.iterdir()), [self.cache / "netlib"])

    def test_generated(self):
        spec = generated(["grid:3:2"])
        self.assertEqual(spec, [Instance("generated", "grid:3:2", "", "")])
        entry = self.records(*spec)[-1]
        self.assertEqual(entry["library"], "generated")
        self.assertEqual(entry["instance"], "grid:3:2")
        self.assertEqual(entry["outcome"], "same")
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
        members = {"qp/qp_b.mtx": "broken", "qp/qp.mtx": json.dumps(SAME)}
        archive = self.archived("qp", members)
        self.assertEqual(self.records(archive)[-1]["outcome"], "same")

    def test_archive_without_matrix(self):
        archive = self.archived("qp", {"../qp.mtx": "same"})
        entry = self.records(archive)[-1]
        self.assertEqual(entry["outcome"], "refused")
        self.assertIn("qp/qp.mtx", entry["detail"])

    def test_shared_archive(self):
        members = {"bard1.nl": "nl", "bard2.nl": "broken"}
        archive = self.archived("macmpec", members)
        path = self.root / "macmpec.txt"
        path.write_text(
            f"bard1 {archive.url}#bard1.nl {archive.sha256} nl\n"
            f"bard2 {archive.url}#bard2.nl {archive.sha256} nl\n"
        )
        entries = self.records(*parse_list(path))
        outcomes = [(entry["instance"], entry["outcome"]) for entry in entries]
        self.assertEqual(outcomes, [("bard1", "same"), ("bard2", "error")])
        folder = self.cache / "macmpec"
        self.assertEqual(list(folder.iterdir()), [folder / "macmpec.tar.gz"])

    def test_member_outside(self):
        members = ("/bard1.nl", "../bard1.nl", "stubs/../bard1.nl")
        archive = self.archived("macmpec", dict.fromkeys(members, "nl"))
        path = self.root / "macmpec.txt"
        for member in members:
            with self.subTest(member):
                path.write_text(
                    f"bard1 {archive.url}#{member} {archive.sha256} nl\n"
                )
                entry = self.records(*parse_list(path))[-1]
                self.assertEqual(entry["outcome"], "refused")
                self.assertIn(member, entry["detail"])

    def test_archive_link(self):
        path = self.file_of("qp.tar.gz")
        path.parent.mkdir(exist_ok=True)
        with tarfile.open(path, "w:gz") as archive:
            link = tarfile.TarInfo("qp/qp.mtx")
            link.type = tarfile.SYMTYPE
            link.linkname = "/etc/passwd"
            archive.addfile(link)
        served = Instance("kkt", "qp", path.as_uri(), sha256_of(path))
        entry = self.records(served)[-1]
        self.assertEqual(entry["outcome"], "refused")

    def test_broken_archive(self):
        archive = self.archived("qp", {"qp/qp.mtx": "same"})
        path = self.file_of("qp.tar.gz")
        path.write_bytes(path.read_bytes()[:-30])
        broken = Instance("kkt", "qp", archive.url, sha256_of(path))
        entry = self.records(broken)[-1]
        self.assertEqual(entry["outcome"], "refused")

    def test_zip(self):
        path = self.zipped({"HS21.QPS": "fixed", "HS35.QPS": "same"})
        self.assertEqual(
            self.records(self.zip_member(path, "HS35.QPS"))[-1]["outcome"],
            "same",
        )

    def test_zip_member_refused(self):
        path = self.zipped({"HS21.QPS": "", "../HS21.QPS": "", "QP/": ""})
        for member in ("", "HS35.QPS", "../HS21.QPS", "QP/"):
            with self.subTest(member):
                entry = self.records(self.zip_member(path, member))[-1]
                self.assertEqual(entry["outcome"], "refused")
                self.assertIn(member or "QPDATA.ZIP", entry["detail"])

    def test_unreadable_zip(self):
        for field, value in ((ZIP_FLAGS, 1), (ZIP_METHOD, 99)):
            with self.subTest(field):
                path = self.zipped({"HS21.QPS": "same"})
                data = bytearray(path.read_bytes())
                data[data.index(ZIP_RECORD) + field] = value
                path.write_bytes(data)
                entry = self.records(self.zip_member(path, "HS21.QPS"))[-1]
                self.assertEqual(entry["outcome"], "refused")
                self.assertIn("cannot be read", entry["detail"])

    def test_broken_zip(self):
        path = self.zipped({"HS21.QPS": "same"})
        path.write_bytes(path.read_bytes()[:-30])
        entry = self.records(self.zip_member(path, "HS21.QPS"))[-1]
        self.assertEqual(entry["outcome"], "refused")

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

    def test_refused_download(self):
        served = self.served("afiro", "same")
        self.file_of("afiro.mps.gz").unlink()
        detail = self.records(served)[-1]["detail"]
        self.assertIn(served.url, detail)
        self.assertIn(str(self.cache / "netlib" / "afiro.mps.gz"), detail)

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
        tool = ["roundtrip"]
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
        self.assertEqual(outcomes, [("crash", "error"), ("same", "same")])


if __name__ == "__main__":
    unittest.main()
