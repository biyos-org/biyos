import argparse
import bz2
import gzip
import hashlib
import json
import math
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.request
import zipfile
import zlib
from dataclasses import dataclass
from http.client import HTTPException
from pathlib import Path, PurePosixPath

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
    zipfile.BadZipFile,
)
ARCHIVE = ".tar.gz"
ZIP = ".zip"
OPENERS = {".gz": gzip.open, ".bz2": bz2.open}
FORMS = ("", "fixed", "nl", "cbf")
GENERATED = "generated"
OPTIMUM = "opt="
MEMBER = "#"
DECIMAL = re.compile(r"-?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?")
FIELDS = {"outcome": str, "times": dict, "figures": dict, "detail": str}
WALL = "wall"


@dataclass(frozen=True)
class Instance:
    library: str
    name: str
    url: str
    sha256: str
    form: str = ""
    optimum: str = ""
    member: str = ""


def finite(text):
    return DECIMAL.fullmatch(text) is not None and math.isfinite(float(text))


def instance_of(library, fields):
    optimum = ""
    if fields[-1].startswith(OPTIMUM):
        optimum = fields.pop().removeprefix(OPTIMUM)
        if not finite(optimum):
            return None
    form = fields[3] if len(fields) == 4 else ""
    if len(fields) not in (3, 4) or form not in FORMS:
        return None
    name, link, sha256 = fields[:3]
    url, _, member = link.partition(MEMBER)
    return Instance(library, name, url, sha256, form, optimum, member)


def parse_list(path):
    library = path.stem
    instances = []
    for number, line in enumerate(path.read_text().splitlines(), 1):
        fields = line.split()
        if not fields or fields[0].startswith("#"):
            continue
        instance = instance_of(library, fields)
        if instance is None:
            raise ValueError(
                f"{path}:{number}: expected name, URL, SHA-256, "
                "maybe a form, maybe opt=<value>"
            )
        instances.append(instance)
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
    try:
        part = download(instance.url, target)
    except (OSError, HTTPException) as error:
        where = f"download {instance.url} to {target} by hand"
        raise ValueError(f"{error}; {where}") from error
    found = sha256_of(part)
    if found != instance.sha256:
        part.unlink()
        raise ValueError(f"SHA-256 {found}, the list has {instance.sha256}")
    return part.replace(target)


def check_inside(wanted):
    path = PurePosixPath(wanted)
    if path.is_absolute() or ".." in path.parts:
        raise ValueError(f"{wanted} names a file outside the archive")


def absent(wanted):
    return ValueError(f"the archive holds no {wanted}")


def unreadable(wanted, reason):
    return ValueError(f"{wanted} in the archive {reason}")


def member_of(archive, wanted):
    try:
        member = archive.getmember(wanted)
    except KeyError:
        raise absent(wanted) from None
    if not member.isfile():
        raise unreadable(wanted, "is not a file")
    return member


def unpacked(fetched, folder, member):
    stem = fetched.name.removesuffix(ARCHIVE)
    wanted = member or f"{stem}/{stem}.mtx"
    check_inside(wanted)
    source = folder / "source"
    with tarfile.open(fetched, "r:gz") as archive:
        entry = member_of(archive, wanted)
        with archive.extractfile(entry) as packed, source.open("wb") as file:
            shutil.copyfileobj(packed, file, CHUNK)
    return source


def zip_entry(archive, wanted):
    try:
        entry = archive.getinfo(wanted)
    except KeyError:
        raise absent(wanted) from None
    if entry.is_dir():
        raise unreadable(wanted, "is not a file")
    return entry


def unzipped(fetched, folder, member):
    if not member:
        raise ValueError(f"the list names no file of {fetched.name}")
    check_inside(member)
    source = folder / "source"
    with zipfile.ZipFile(fetched) as archive:
        entry = zip_entry(archive, member)
        try:
            with archive.open(entry) as packed, source.open("wb") as file:
                shutil.copyfileobj(packed, file, CHUNK)
        except RuntimeError as error:
            raise unreadable(member, f"cannot be read: {error}") from None
    return source


def expanded(fetched, folder, member):
    if fetched.name.endswith(ARCHIVE):
        return unpacked(fetched, folder, member)
    if fetched.suffix.lower() == ZIP:
        return unzipped(fetched, folder, member)
    opener = OPENERS.get(fetched.suffix)
    if opener is None:
        return fetched
    source = folder / "source"
    with opener(fetched, "rb") as packed, source.open("wb") as file:
        shutil.copyfileobj(packed, file, CHUNK)
    return source


def last_line(text):
    return text.rstrip().rpartition("\n")[2]


def number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def seconds(value):
    return number(value) and math.isfinite(value) and value >= 0


def figure(value):
    return number(value) or isinstance(value, str)


def well_formed(found):
    if not isinstance(found, dict) or found.keys() != FIELDS.keys():
        return False
    if not all(isinstance(found[name], kind) for name, kind in FIELDS.items()):
        return False
    times = found["times"]
    if WALL in times or not all(seconds(value) for value in times.values()):
        return False
    return all(figure(value) for value in found["figures"].values())


def record_in(output):
    try:
        found = json.loads(last_line(output))
    except ValueError:
        return None
    return found if well_formed(found) else None


def verdict(outcome, detail, times=None):
    return {
        "outcome": outcome,
        "times": times or {},
        "detail": detail,
        "figures": {},
    }


def failure_of(done, missing):
    reason = last_line(done.stderr) or missing
    return f"exit {done.returncode}: {reason}"


def judged(done):
    found = record_in(done.stdout)
    if found is None:
        return verdict("error", failure_of(done, "no record"))
    if done.returncode < 0:
        return verdict("error", failure_of(done, "killed after its record"))
    return found


def measured(tool, source, scratch, limit, instance):
    command = [*tool, "--scratch", str(scratch), str(source)]
    command += [instance.form] if instance.form else []
    command += ["--optimum", instance.optimum] if instance.optimum else []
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
        return verdict("timeout", f"over {limit} s", {WALL: limit})
    found = judged(done)
    found["times"][WALL] = time.monotonic() - start
    return found


def source_of(instance, cache, folder):
    if instance.library == GENERATED:
        return instance.name
    return expanded(fetch(instance, cache), folder, instance.member)


def attempt(instance, cache, tool, limit):
    with tempfile.TemporaryDirectory(dir=cache) as name:
        folder = Path(name)
        try:
            source = source_of(instance, cache, folder)
        except FAILURES as error:
            return verdict("refused", str(error))
        scratch = folder / "scratch"
        scratch.mkdir()
        return measured(tool, source, scratch, limit, instance)


def record_of(instance, found, stamp):
    return {
        "library": instance.library,
        "instance": instance.name,
        "outcome": found["outcome"],
        "times": found["times"],
        "detail": found["detail"],
        "figures": found["figures"],
        **stamp,
    }


def run(instances, cache, tool, record, limit, stamp):
    with record.open("a") as file:
        for instance in instances:
            found = attempt(instance, cache, tool, limit)
            entry = record_of(instance, found, stamp)
            file.write(json.dumps(entry) + "\n")
            file.flush()
            print(
                instance.library,
                instance.name,
                found["outcome"],
                found["detail"],
                flush=True,
            )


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


def names_in(path):
    names = []
    for number, line in enumerate(path.read_text().splitlines(), 1):
        fields = line.split()
        if not fields or fields[0].startswith("#"):
            continue
        if len(fields) != 1:
            raise ValueError(f"{path}:{number}: expected one name")
        names.append(fields[0])
    if not names:
        raise ValueError(f"{path}: no name")
    return names


def listed_in(path, instances):
    names = names_in(path)
    known = {instance.name for instance in instances}
    unknown = [name for name in names if name not in known]
    if unknown:
        raise ValueError(f"{path}: in no list: {' '.join(unknown)}")
    return names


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
    parser.add_argument("--record", type=Path, required=True)
    parser.add_argument("--repository", type=Path, required=True)
    parser.add_argument("--limit", type=float, default=LIMIT_SECONDS)
    parser.add_argument("--only", nargs="+", default=[])
    parser.add_argument("--only-file", type=Path)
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
    names = given.only
    if given.only_file:
        names = names + listed_in(given.only_file, instances)
    given.cache.mkdir(parents=True, exist_ok=True)
    run(
        chosen(instances, names),
        given.cache,
        given.tool,
        given.record,
        given.limit,
        stamp_of(given.repository, given.tool),
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
