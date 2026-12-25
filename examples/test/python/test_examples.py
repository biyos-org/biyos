import subprocess
import sys

import pytest

NAMES = [
    "errors",
    "events",
    "integer",
    "model/copies",
    "model/evaluation",
    "model/expressions",
    "model/model",
    "model/piecewise",
    "options",
    "ship",
    "solve",
    "start",
    "threads",
]


def name_of(path, examples):
    return path.relative_to(examples).with_suffix("").as_posix()


@pytest.fixture
def examples(request):
    return request.config.rootpath / "code" / "python"


def test_listed(examples):
    found = examples.rglob("*.py")
    assert sorted(name_of(path, examples) for path in found) == NAMES


@pytest.mark.parametrize("name", NAMES)
def test_example(examples, name):
    path = examples / f"{name}.py"
    command = [sys.executable, str(path)]
    ran = subprocess.run(command, check=False, capture_output=True, text=True)
    assert ran.returncode == 0, ran.stderr
