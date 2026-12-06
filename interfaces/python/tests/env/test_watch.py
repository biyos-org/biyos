import os
import signal
import socket
import stat
import threading
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from functools import partial

import pytest

import biyos
from biyos import EventKind, EventLevel, FileFormat, Termination
from biyos._capi import lib
from samples import LP_MPS, written
from spies import preceded

WAIT = 10
JOIN = threading.Thread.join
READONLY = "is read-only while delivering an event"
SUBREAD = """
import biyos
from biyos import FileFormat
with biyos.Env() as env:
    with biyos.Model.read(env, {path!r}, FileFormat.MPS) as model:
        assert model.getnvar() == 2
"""


class Requests:
    def __init__(self, function):
        self._function = function
        self.handles = []
        self._changed = threading.Condition()

    def __call__(self, handle):
        status = self._function(handle)
        with self._changed:
            self.handles.append(handle.value)
            self._changed.notify_all()
        return status

    def reach(self, count):
        with self._changed:
            return self._changed.wait_for(
                lambda: len(self.handles) >= count, WAIT
            )


@pytest.fixture(autouse=True)
def untouched():
    before = wakeup()
    threads = threading.active_count()
    yield
    assert wakeup() == before
    assert threading.active_count() == threads


@pytest.fixture
def requests(monkeypatch):
    requests = Requests(lib.BIYOS_interrupt)
    monkeypatch.setattr(lib, "BIYOS_interrupt", requests)
    return requests


@pytest.fixture
def sigint():
    previous = signal.signal(signal.SIGINT, signal.default_int_handler)
    yield
    signal.signal(signal.SIGINT, previous)


@pytest.fixture
def caught():
    caught = []
    handler = partial(catch, caught)
    previous = {
        number: signal.signal(number, handler)
        for number in (signal.SIGINT, signal.SIGTERM)
    }
    yield caught
    for number, handler in previous.items():
        signal.signal(number, handler)


@pytest.fixture
def owner():
    reader, writer = socket.socketpair()
    with reader, writer:
        writer.setblocking(False)
        reader.setblocking(False)
        previous = signal.set_wakeup_fd(writer.fileno())
        yield reader
        signal.set_wakeup_fd(previous)


@pytest.fixture
def env():
    with biyos.Env() as env:
        yield env


@pytest.fixture
def path(tmp_path):
    return written(tmp_path / "lp.mps", LP_MPS)


@pytest.fixture
def fifo(tmp_path):
    if not hasattr(os, "mkfifo"):
        pytest.skip("named pipes are POSIX only")
    path = tmp_path / "lp.mps"
    os.mkfifo(path)
    return path


def wakeup():
    current = signal.set_wakeup_fd(-1)
    signal.set_wakeup_fd(current)
    return current


def catch(caught, number, frame):
    caught.append(number)


def feed(fifo, requests, count, reached):
    with open(fifo, "w") as stream:
        for number in range(1, count + 1):
            signal.raise_signal(signal.SIGINT)
            reached.append(requests.reach(number))
        stream.write(LP_MPS)


@contextmanager
def fed(fifo, requests, count):
    reached = []
    arguments = (fifo, requests, count, reached)
    feeder = threading.Thread(target=feed, args=arguments)
    feeder.start()
    try:
        yield reached
    finally:
        os.close(os.open(fifo, os.O_RDONLY | os.O_NONBLOCK))
        feeder.join(WAIT)


def interject(monkeypatch, number):
    action = partial(signal.raise_signal, number)
    reader = partial(preceded, [action], lib.BIYOS_readmdl)
    monkeypatch.setattr(lib, "BIYOS_readmdl", reader)


def fail(*arguments):
    raise RuntimeError("reader failed")


def watchers():
    threads = threading.enumerate()
    return [thread for thread in threads if thread.name.endswith("(_watch)")]


def ended(registered):
    for watcher in watchers():
        watcher.join(WAIT)
    registered.append(stat.S_ISSOCK(os.fstat(wakeup()).st_mode))


def swapped(calls, function, fd, **keywords):
    previous = function(fd, **keywords)
    calls.append(fd)
    if len(calls) == 2:
        raise KeyboardInterrupt
    return previous


def joined(thread, timeout=None):
    JOIN(thread, timeout)
    raise KeyboardInterrupt


def freed(lock, held, function, handle):
    held.append(lock.locked())
    return function(handle)


def record(seen, event):
    seen.append(threading.current_thread())


def close(env, closed, event):
    if not closed:
        closed.append(True)
        env.close()


def noted(order, name, function, handle):
    order.append(name)
    return function(handle)


def counted(calls, function, *arguments, **keywords):
    calls.append(threading.current_thread())
    return function(*arguments, **keywords)


def attempt(actions, errors, event):
    while actions:
        action = actions.pop(0)
        with pytest.raises(biyos.Error) as error:
            action()
        errors.append(str(error.value))


def read(env, path):
    with biyos.Model.read(env, path, FileFormat.MPS) as model:
        return model.getnvar()


def write(env, path):
    with biyos.Model.read(env, path, FileFormat.MPS) as model:
        model.write(path, FileFormat.MPS)


def readrepro(env, path):
    with biyos.Model.read(env, path, FileFormat.MPS) as model:
        model.writerepro(path.with_suffix(".repro"))
        with biyos.Model.readrepro(env, path.with_suffix(".repro")):
            pass


def solve(env, path):
    model = biyos.Model.read(env, path, FileFormat.MPS)
    with model, model.solve() as res:
        return res.gettrm()


def signalled(requests, event):
    if not requests.handles:
        signal.raise_signal(signal.SIGINT)
        requests.reach(1)


def test_signal(env, fifo, requests, sigint):
    with fed(fifo, requests, 1) as reached, pytest.raises(KeyboardInterrupt):
        read(env, fifo)
    assert reached == [True]
    assert requests.handles == [env._handle.value]
    assert env.getopt("seed") == 0


def test_second(env, fifo, requests, sigint):
    with fed(fifo, requests, 2) as reached, pytest.raises(KeyboardInterrupt):
        read(env, fifo)
    assert reached == [True, True]
    assert len(requests.handles) == 2
    assert env.getopt("seed") == 0


def test_request(env, path, requests, caught, monkeypatch):
    interject(monkeypatch, signal.SIGINT)
    assert read(env, path) == 2
    assert caught == [signal.SIGINT]
    assert requests.handles == [env._handle.value]


def test_sigterm(env, path, requests, caught, monkeypatch):
    interject(monkeypatch, signal.SIGTERM)
    assert read(env, path) == 2
    assert caught == [signal.SIGTERM]
    assert requests.handles == []


@pytest.mark.skipif(os.name != "posix", reason="forwarded on POSIX only")
def test_forward(env, path, caught, owner, monkeypatch):
    interject(monkeypatch, signal.SIGTERM)
    read(env, path)
    assert owner.recv(8) == bytes([signal.SIGTERM])


def test_restore(env, path, owner, monkeypatch):
    before = wakeup()
    monkeypatch.setattr(lib, "BIYOS_readmdl", fail)
    with pytest.raises(RuntimeError, match="reader failed"):
        read(env, path)
    assert wakeup() == before


def test_solve(env, path, requests, caught):
    hook = partial(signalled, requests)
    env.addhook(hook, EventKind.ITERATION, EventLevel.INFO)
    assert solve(env, path) == Termination.STOP
    assert caught == [signal.SIGINT]
    assert requests.handles == [env._handle.value]


@pytest.mark.parametrize("function", [read, write, readrepro, solve])
def test_hooks(env, path, function):
    seen = []
    env.addhook(partial(record, seen), EventKind.SPAN, EventLevel.DEBUG)
    function(env, path)
    assert seen
    assert set(seen) == {threading.main_thread()}


def test_inline(env, path, monkeypatch):
    swaps = []
    swap = partial(counted, swaps, signal.set_wakeup_fd)
    monkeypatch.setattr(signal, "set_wakeup_fd", swap)
    with ThreadPoolExecutor(1) as pool:
        assert pool.submit(read, env, path).result() == 2
    assert swaps == []
    read(env, path)
    assert swaps == [threading.main_thread()] * 2


def test_nested(env, path):
    errors = []
    hook = partial(attempt, [partial(read, env, path)], errors)
    env.addhook(hook, EventKind.SPAN, EventLevel.DEBUG)
    assert read(env, path) == 2
    assert [READONLY in error for error in errors] == [True]


def test_event(env, path):
    errors = []
    messages = []
    hook = partial(attempt, [partial(env.getopt, "unknown")], errors)
    env.addhook(hook, EventKind.SPAN, EventLevel.DEBUG)
    env.addhook(messages.append, EventKind.MESSAGE, EventLevel.ERROR)
    read(env, path)
    assert len(errors) == 1
    assert "option 'unknown'" in errors[0]


def test_refused(env, path):
    errors = []
    with biyos.Model(env) as other:
        actions = [partial(env.setopt, "seed", 3), other.addvar]
        hook = partial(attempt, actions, errors)
        env.addhook(hook, EventKind.SPAN, EventLevel.DEBUG)
        read(env, path)
        assert other.getnvar() == 0
    assert [READONLY in error for error in errors] == [True, True]
    assert env.getopt("seed") == 0


def test_closed(env, requests):
    env.close()
    env._request()
    assert requests.handles == []


def test_freed(path, caught, monkeypatch):
    order = []
    closed = []
    for name in ("BIYOS_interrupt", "BIYOS_freeenv"):
        spy = partial(noted, order, name, getattr(lib, name))
        monkeypatch.setattr(lib, name, spy)
    interject(monkeypatch, signal.SIGINT)
    env = biyos.Env()
    hook = partial(close, env, closed)
    env.addhook(hook, EventKind.SPAN, EventLevel.DEBUG)
    biyos.Model.read(env, path, FileFormat.MPS)
    assert closed == [True]
    assert order == ["BIYOS_interrupt", "BIYOS_freeenv"]


@pytest.mark.skipif(os.name != "posix", reason="fstat reads POSIX fds")
def test_died(env, path, caught, monkeypatch):
    errors = []
    registered = []
    monkeypatch.setattr(threading, "excepthook", errors.append)
    monkeypatch.setattr(lib, "BIYOS_interrupt", fail)
    actions = [
        partial(signal.raise_signal, signal.SIGINT),
        partial(ended, registered),
    ]
    reader = partial(preceded, actions, lib.BIYOS_readmdl)
    monkeypatch.setattr(lib, "BIYOS_readmdl", reader)
    assert read(env, path) == 2
    assert [error.exc_type for error in errors] == [RuntimeError]
    assert registered == [True]


def test_interrupted(env, path, monkeypatch):
    calls = []
    swap = partial(swapped, calls, signal.set_wakeup_fd)
    monkeypatch.setattr(signal, "set_wakeup_fd", swap)
    with pytest.raises(KeyboardInterrupt):
        read(env, path)
    assert len(calls) == 2


@pytest.mark.skipif(os.name != "posix", reason="forwarded on POSIX only")
def test_joined(env, path, caught, owner, monkeypatch):
    monkeypatch.setattr(threading.Thread, "join", joined)
    interject(monkeypatch, signal.SIGTERM)
    with pytest.raises(KeyboardInterrupt):
        read(env, path)
    assert owner.recv(8) == bytes([signal.SIGTERM])


def test_finalizer(monkeypatch):
    held = []
    env = biyos.Env()
    spy = partial(freed, env._lock, held, lib.BIYOS_freeenv)
    monkeypatch.setattr(lib, "BIYOS_freeenv", spy)
    env._free()
    assert held == [True]


def test_isolated(path):
    interpreters = pytest.importorskip("concurrent.interpreters")
    interpreter = interpreters.create()
    try:
        interpreter.exec(SUBREAD.format(path=str(path)))
    finally:
        interpreter.close()


def test_legacy(path):
    interpreters = pytest.importorskip("_interpreters")
    interpreter = interpreters.create(interpreters.new_config("legacy"))
    try:
        failure = interpreters.run_string(
            interpreter, SUBREAD.format(path=str(path))
        )
    finally:
        interpreters.destroy(interpreter)
    assert failure is None
