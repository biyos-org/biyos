import argparse
import bz2
import gzip
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.request
import zlib
from dataclasses import dataclass
from http.client import HTTPException
from pathlib import Path

CHUNK = 1 << 20
FETCH_SECONDS = 300
LIMIT_SECONDS = 600.0
FAILURES = (
    OSError,
    ValueError,
    EOFError,
    zlib.error,
    HTTPException,
    tarfile.TarError,
)
ARCHIVE = ".tar.gz"
OPENERS = {".gz": gzip.open, ".bz2": bz2.open}
FORMS = ("", "fixed", "nl", "cbf")
GENERATED = "generated"
FIGURES = (
    "size",
    "nonzeros",
    "summed",
    "entries",
    "stored",
    "flops",
    "front",
    "supernodes",
    "positive",
    "negative",
    "zero",
    "delayed",
    "perturbed",
    "claim",
    "backward",
    "repeats",
)


@dataclass(frozen=True)
class Check:
    outcomes: dict
    phases: tuple
    scratch: bool
    figures: tuple = ()


CHECKS = {
    "roundtrip": Check(
        {0: "same", 1: "differs", 2: "error", 3: "unwritable"},
        ("read", "write", "reread"),
        True,
    ),
    "derivs": Check(
        {0: "agree", 1: "disagree", 2: "error"},
        ("read", "eval"),
        False,
    ),
    "linalg": Check(
        {
            0: "solved",
            1: "inaccurate",
            2: "error",
            3: "mismatch",
            4: "singular",
        },
        ("analyse", "factor", "refactor", "solve"),
        False,
        FIGURES,
    ),
}


@dataclass(frozen=True)
class Instance:
    library: str
    name: str
    url: str
    sha256: str
    form: str = ""


def parse_list(path):
    library = path.stem
    instances = []
    for number, line in enumerate(path.read_text().splitlines(), 1):
        fields = line.split()
        if not fields or fields[0].startswith("#"):
            continue
        form = fields[3] if len(fields) == 4 else ""
        if len(fields) not in (3, 4) or form not in FORMS:
            raise ValueError(
                f"{path}:{number}: expected name, URL, SHA-256, maybe a form"
            )
        instances.append(Instance(library, *fields[:3], form))
    return instances


def generated(specs):
    return [Instance(GENERATED, spec, "", "") for spec in specs]


def sha256_of(path):
    digest = hashlib.sha256()
    with path.open("rb") as file:
        while chunk := file.read(CHUNK):
            digest.update(chunk)
    return digest.hexdigest()


def download(url, target):
    part = target.with_name(target.name + ".part")
    try:
        with urllib.request.urlopen(url, timeout=FETCH_SECONDS) as response:
            with part.open("wb") as file:
                shutil.copyfileobj(response, file, CHUNK)
    except BaseException:
        part.unlink(missing_ok=True)
        raise
    return part


def fetch(instance, cache):
    target = cache / instance.library / instance.url.rsplit("/", 1)[-1]
    if target.is_file() and sha256_of(target) == instance.sha256:
        return target
    target.parent.mkdir(parents=True, exist_ok=True)
    part = download(instance.url, target)
    found = sha256_of(part)
    if found != instance.sha256:
        part.unlink()
        raise ValueError(f"SHA-256 {found}, the list has {instance.sha256}")
    return part.replace(target)


def member_of(archive, wanted):
    try:
        member = archive.getmember(wanted)
    except KeyError:
        raise ValueError(f"the archive holds no {wanted}") from None
    if not member.isfile():
        raise ValueError(f"{wanted} in the archive is not a file")
    return member


def unpacked(fetched, folder):
    stem = fetched.name.removesuffix(ARCHIVE)
    wanted = f"{stem}/{stem}.mtx"
    source = folder / "source"
    with tarfile.open(fetched, "r:gz") as archive:
        member = member_of(archive, wanted)
        with archive.extractfile(member) as packed, source.open("wb") as file:
            shutil.copyfileobj(packed, file, CHUNK)
    return source


def expanded(fetched, folder):
    if fetched.name.endswith(ARCHIVE):
        return unpacked(fetched, folder)
    opener = OPENERS.get(fetched.suffix)
    if opener is None:
        return fetched
    source = folder / "source"
    with opener(fetched, "rb") as packed, source.open("wb") as file:
        shutil.copyfileobj(packed, file, CHUNK)
    return source


def last_line(text):
    lines = text.strip().splitlines()
    return lines[-1] if lines else ""


def timings(output, phases):
    times = {}
    for line in output.splitlines():
        fields = line.split()
        if len(fields) == 2 and fields[0] in phases:
            times[fields[0]] = float(fields[1])
    return times


def value_of(text):
    try:
        return float(text)
    except ValueError:
        return text


def figures_of(output, names):
    figures = {}
    for line in output.splitlines():
        fields = line.split()
        if len(fields) == 2 and fields[0] in names:
            figures[fields[0]] = value_of(fields[1])
    return figures


def failure_of(done):
    code = f"exit {done.returncode}"
    reason = last_line(done.stderr)
    return f"{code}: {reason}" if reason else code


def judged(done, check):
    outcome = check.outcomes.get(done.returncode, "crash")
    if outcome in ("error", "crash"):
        return outcome, {}, failure_of(done), {}
    times = timings(done.stdout, check.phases)
    detail = last_line(done.stdout) if done.returncode else ""
    return outcome, times, detail, figures_of(done.stdout, check.figures)


def measured(tool, check, source, scratch, limit, form):
    written = [str(scratch)] if check.scratch else []
    command = [*tool, str(source), *written, *([form] if form else [])]
    start = time.monotonic()
    try:
        done = subprocess.run(
            command,
            capture_output=True,
            text=True,
            errors="replace",
            timeout=limit,
        )
    except subprocess.TimeoutExpired:
        return "timeout", {"wall": limit}, f"over {limit} s", {}
    outcome, times, detail, figures = judged(done, check)
    times["wall"] = time.monotonic() - start
    return outcome, times, detail, figures


def source_of(instance, cache, folder):
    if instance.library == GENERATED:
        return instance.name
    return expanded(fetch(instance, cache), folder)


def attempt(instance, cache, tool, check, limit):
    with tempfile.TemporaryDirectory(dir=cache) as name:
        folder = Path(name)
        try:
            source = source_of(instance, cache, folder)
        except FAILURES as error:
            return "refused", {}, str(error), {}
        scratch = folder / "written"
        return measured(tool, check, source, scratch, limit, instance.form)


def record_of(instance, outcome, times, detail, figures, stamp):
    return {
        "library": instance.library,
        "instance": instance.name,
        "outcome": outcome,
        "times": times,
        "detail": detail,
        "figures": figures,
        **stamp,
    }


def run(instances, cache, tool, check, record, limit, stamp):
    with record.open("a") as file:
        for instance in instances:
            outcome, times, detail, figures = attempt(
                instance, cache, tool, check, limit
            )
            entry = record_of(instance, outcome, times, detail, figures, stamp)
            file.write(json.dumps(entry) + "\n")
            file.flush()
            print(instance.library, instance.name, outcome, detail, flush=True)


def commit_of(folder):
    done = subprocess.run(
        ["git", "-C", str(folder), "rev-parse", "HEAD"],
        capture_output=True,
        text=True,
    )
    return done.stdout.strip() if done.returncode == 0 else None


def committed_at(folder):
    done = subprocess.run(
        ["git", "-C", str(folder), "log", "-1", "--format=%ct"],
        capture_output=True,
        text=True,
    )
    return int(done.stdout) if done.returncode == 0 else None


def stale(executable, committed):
    path = shutil.which(executable)
    if path is None:
        return f"{executable}: no such tool"
    if committed is not None and os.path.getmtime(path) < committed:
        return f"{path}: built before the commit the record would name"
    return None


def machine_of():
    return {
        "host": platform.node(),
        "system": platform.platform(),
        "arch": platform.machine(),
        "cpus": os.cpu_count(),
        "python": platform.python_version(),
    }


def stamp_of(repository, tool):
    return {
        "commit": commit_of(repository),
        "machine": machine_of(),
        "tool": tool,
    }


def chosen(instances, names):
    if not names:
        return instances
    return [instance for instance in instances if instance.name in names]


def arguments(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--lists", type=Path, nargs="+", default=[])
    parser.add_argument("--generate", nargs="+", default=[])
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--tool", nargs="+", required=True)
    parser.add_argument("--check", choices=CHECKS, default="roundtrip")
    parser.add_argument("--record", type=Path, required=True)
    parser.add_argument("--repository", type=Path, required=True)
    parser.add_argument("--limit", type=float, default=LIMIT_SECONDS)
    parser.add_argument("--only", nargs="+", default=[])
    given = parser.parse_args(argv)
    if not given.lists and not given.generate:
        parser.error("needs --lists or --generate")
    return given


def main():
    given = arguments()
    problem = stale(given.tool[0], committed_at(given.repository))
    if problem:
        sys.exit(problem)
    instances = [
        instance for path in given.lists for instance in parse_list(path)
    ] + generated(given.generate)
    given.cache.mkdir(parents=True, exist_ok=True)
    run(
        chosen(instances, given.only),
        given.cache,
        given.tool,
        CHECKS[given.check],
        given.record,
        given.limit,
        stamp_of(given.repository, given.tool),
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
