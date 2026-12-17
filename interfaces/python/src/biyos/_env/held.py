import weakref
from collections.abc import Callable, Iterator
from contextlib import contextmanager
from ctypes import byref, c_void_p
from typing import ClassVar

from biyos._capi import lib
from biyos._convert.handles import Handles
from biyos._env.env import Env
from biyos._error import Error


class Held:
    _noun: ClassVar[str]
    _freer: ClassVar[str]

    def _start(self, env: Env) -> None:
        self._env = env
        self._handle = c_void_p()
        self._depth = 0
        self._closing = False

    def _handles(self) -> Handles:
        raise NotImplementedError

    def _kept(self) -> object:
        return None

    def _make(self, function: Callable[..., None], *arguments: object) -> None:
        handles = self._handles()
        handle = self._handle
        handles.add(handle)
        try:
            function(*arguments, byref(handle))
        finally:
            if handle.value is None:
                handles.take(handle)

    def _hold(self) -> None:
        park = self._handles().park
        self._free = weakref.finalize(self, park, self._handle, self._kept())

    def _open(self) -> bool:
        if self._closing:
            return False
        return self._free.alive and self._env._open()

    def _release(self) -> bool:
        if not self._open():
            return False
        if self._depth > 0:
            self._closing = True
            return False
        if not self._env._relay.idle():
            self._free()
            return False
        handles = self._handles()
        handles.take(self._handle)
        if self._free.detach() is None:
            return False
        try:
            self._env._run(getattr(lib, self._freer), self._handle)
        except Error:
            handles.add(self._handle)
            self._hold()
            raise
        return True

    def _checked(
        self, function: Callable[..., int], *arguments: object
    ) -> None:
        with self._env._busy():
            self._run(function, *arguments)

    def _run(self, function: Callable[..., int], *arguments: object) -> None:
        with self._entered():
            self._env._run(function, self._handle, *arguments)

    @contextmanager
    def _entered(self) -> Iterator[None]:
        self._depth += 1
        try:
            if not self._open():
                raise ValueError(f"the {self._noun} is closed")
            yield
        finally:
            self._depth -= 1
            self._settle()

    def _settle(self) -> None:
        if self._depth == 0 and self._closing:
            self._free()
