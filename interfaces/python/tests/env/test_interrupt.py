from concurrent.futures import ThreadPoolExecutor
from functools import partial

import pytest

import biyos
from biyos import EventKind, EventLevel
from biyos._capi import lib
from spies import followed


@pytest.fixture
def interrupts(monkeypatch):
    interrupts = []
    spy = partial(recorded, interrupts, lib.BIYOS_interrupt)
    monkeypatch.setattr(lib, "BIYOS_interrupt", spy)
    return interrupts


def recorded(interrupts, function, handle):
    interrupts.append(handle.value)
    return function(handle)


def halt(event):
    raise KeyboardInterrupt


def fail(event):
    raise RuntimeError("hook failed")


def interrupt_aside(env, event):
    with ThreadPoolExecutor(1) as pool:
        pool.submit(env.interrupt).result()


def test_interrupt(interrupts):
    with biyos.Env() as env:
        assert env.interrupt() is None
        assert interrupts == [env._handle.value]
        assert env.getopt("seed") == 0


def test_closed(interrupts):
    env = biyos.Env()
    env.close()
    with pytest.raises(ValueError, match="the environment is closed"):
        env.interrupt()
    assert interrupts == []


def test_thread(interrupts):
    with biyos.Env() as env:
        hook = partial(interrupt_aside, env)
        env.addhook(hook, EventKind.MESSAGE, EventLevel.ERROR)
        with pytest.raises(biyos.Error, match="option 'seed'"):
            env.setopt("seed", -1)
        assert interrupts == [env._handle.value]


def test_keyboard(interrupts, monkeypatch):
    with biyos.Env() as env:
        mark = partial(interrupts.append, "returned")
        spy = partial(followed, [mark], lib.BIYOS_getoptid)
        monkeypatch.setattr(lib, "BIYOS_getoptid", spy)
        env.addhook(halt, EventKind.MESSAGE, EventLevel.ERROR)
        with pytest.raises(KeyboardInterrupt):
            env.getopt("unknown")
        assert interrupts == [env._handle.value, "returned"]
        assert env.getopt("seed") == 0


def test_failure(interrupts):
    with biyos.Env() as env:
        env.addhook(fail, EventKind.MESSAGE, EventLevel.ERROR)
        with pytest.raises(RuntimeError, match="hook failed"):
            env.setopt("seed", -1)
        assert interrupts == []


def test_model(interrupts):
    with biyos.Env() as env, biyos.Model(env) as model:
        hook = partial(interrupt_aside, env)
        model.addhook(hook, EventKind.MESSAGE, EventLevel.ERROR)
        with pytest.raises(biyos.Error, match="option 'seed'"):
            model.setopt("seed", -1)
        assert interrupts == [env._handle.value]


def test_model_halt(interrupts):
    with biyos.Env() as env, biyos.Model(env) as model:
        model.addhook(halt, EventKind.MESSAGE, EventLevel.ERROR)
        with pytest.raises(KeyboardInterrupt):
            model.setopt("seed", -1)
        assert interrupts == [env._handle.value]
        assert model.getopt("seed") == 0
