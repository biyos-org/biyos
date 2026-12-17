import threading
import weakref
from collections.abc import Callable, Iterator
from contextlib import contextmanager
from ctypes import byref, c_char_p, c_void_p
from enum import IntEnum
from functools import partial
from typing import TYPE_CHECKING, NoReturn

from biyos import _capi
from biyos._capi import lib
from biyos._convert.handles import Handles
from biyos._convert.integers import integer
from biyos._convert.numbers import (
    Index,
    Real,
    c_index,
    c_integer,
    c_mask,
    c_real,
)
from biyos._convert.text import encoded, text
from biyos._env import values
from biyos._env.event import Event, EventKind, EventLevel
from biyos._env.hooks import Hooks, checked_hook
from biyos._env.options import ENUMS, Masks, OptionScope
from biyos._env.relay import Relay
from biyos._env.values import Scalar, Value
from biyos._env.watch import watched
from biyos._error import Error, check
from biyos._factor import LinearSolver, checked_solver
from biyos._versions import Versions, version_text

if TYPE_CHECKING:
    from biyos._model.model import Model


def _name(name: str) -> bytes:
    if not isinstance(name, str):
        found = type(name).__name__
        raise TypeError(f"option name must be a str, not {found}")
    return encoded(name)


_SETTERS: dict[int, Callable[..., int]] = {
    _capi.OPTKND_BOOL: lib.BIYOS_setenvboolopt,
    _capi.OPTKND_INT: lib.BIYOS_setenvintopt,
    _capi.OPTKND_DBL: lib.BIYOS_setenvdblopt,
    _capi.OPTKND_STR: lib.BIYOS_setenvstropt,
    _capi.OPTKND_ENUM: lib.BIYOS_setenvintopt,
    _capi.OPTKND_FLG: lib.BIYOS_setenvflgopt,
}

_GETTERS: dict[int, Callable[..., int]] = {
    _capi.OPTKND_BOOL: lib.BIYOS_getenvboolopt,
    _capi.OPTKND_INT: lib.BIYOS_getenvintopt,
    _capi.OPTKND_DBL: lib.BIYOS_getenvdblopt,
    _capi.OPTKND_STR: lib.BIYOS_getenvstropt,
    _capi.OPTKND_ENUM: lib.BIYOS_getenvintopt,
    _capi.OPTKND_FLG: lib.BIYOS_getenvflgopt,
}

_DEFAULTS: dict[int, Callable[..., int]] = {
    _capi.OPTKND_BOOL: lib.BIYOS_getoptbooldflt,
    _capi.OPTKND_INT: lib.BIYOS_getoptintdflt,
    _capi.OPTKND_DBL: lib.BIYOS_getoptdbldflt,
    _capi.OPTKND_STR: lib.BIYOS_getoptstrdflt,
    _capi.OPTKND_ENUM: lib.BIYOS_getoptintdflt,
}

_NOUNS = {
    _capi.OPTKND_BOOL: "a bool",
    _capi.OPTKND_INT: "an int",
    _capi.OPTKND_DBL: "a double",
    _capi.OPTKND_STR: "a string",
    _capi.OPTKND_ENUM: "an enum",
    _capi.OPTKND_FLG: "flags",
}

_RANGED = {_capi.OPTKND_INT, _capi.OPTKND_DBL}


def _release(
    lock: threading.Lock, held: tuple[Handles, ...], handle: c_void_p
) -> int:
    with lock:
        for handles in held:
            handles.release()
        status: int = lib.BIYOS_freeenv(handle)
    return status


class Env:
    """An environment: the options and the hooks every model made on it shares.

    A model may also hold its own value of an option, which it reads before
    the environment's.

    The environment is closed by ``close``, on leaving a ``with`` block, or
    when it is collected, and closing it closes the models and the results
    still open on it.

    Raises
    ------
    Error
        When the environment cannot be created.

    See Also
    --------
    BIYOS_newenv, BIYOS_freeenv
    """

    def __init__(self) -> None:
        handle = c_void_p()
        status = lib.BIYOS_newenv(byref(handle))
        if status != _capi.OK:
            raise Error("cannot create the environment", status)
        self._handle = handle
        self._lock = threading.Lock()
        self._models = Handles("BIYOS_freemdl")
        self._results = Handles("BIYOS_freeres")
        self._held = (self._models, self._results)
        self._owners: weakref.WeakValueDictionary[int, Model] = (
            weakref.WeakValueDictionary()
        )
        self._arm()
        self._relay = Relay(handle, self._owners)
        self._hooks = Hooks(self._relay, self._owners)
        self._factors: dict[str, LinearSolver] = {}
        self._calls = 0
        self._closing = False
        self._pending = False

    def __enter__(self) -> "Env":
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.close()

    def __copy__(self) -> NoReturn:
        raise TypeError("an environment cannot be copied")

    def __deepcopy__(self, memo: dict[int, object]) -> NoReturn:
        self.__copy__()

    def close(self) -> None:
        """Free the environment and every model and result made on it.

        The models and results still open are closed first, so using one
        afterwards raises ``ValueError``. Closing a freed environment does
        nothing. Closed during a call on it or on one of its models, by a
        hook or a finalizer, it reads as closed at once and is freed when the
        outermost call returns. Such a deferred close never raises.

        Raises
        ------
        Error
            When the free is refused because a model or a result is still
            allocated, as after an interrupted ``Model.close``. An exception
            raised by a hook during the refusal is raised instead. The
            environment stays allocated, and only a later ``close`` or its
            collection tries again; a failed collection is silent.

        See Also
        --------
        BIYOS_freeenv
        """
        self._closing = True
        self._pending = True
        if self._calls == 0:
            self._run(self._dispose)

    def setopt(self, name: str, val: Value) -> None:
        """Set an option.

        Parameters
        ----------
        name
            The name of the option, such as ``"maxtime"``.
        val
            The new value, of the type the option's kind takes. An enum
            option takes a member of its class, such as
            ``Checking.FULL``, or its number. A flags option takes a
            ``Masks`` or a pair of ``int``: the parts forced on, then the
            parts forced off.

        Raises
        ------
        TypeError
            When ``val`` does not match the option's kind.
        OverflowError
            When a mask of a flags option is negative or wider than 64 bits.
        Error
            When the name is unknown or the value is refused.

        See Also
        --------
        BIYOS_setenvboolopt, BIYOS_setenvintopt,
        BIYOS_setenvdblopt, BIYOS_setenvstropt,
        BIYOS_setenvflgopt
        """
        option, kind = self._lookup(name)
        self._checked(
            _SETTERS[kind], option, *values.arguments(name, kind, val)
        )

    def getopt(self, name: str) -> Value:
        """Read an option.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        val
            The value, of the type the option's kind gives. An enum
            option gives a member of its class, such as
            ``Checking.CHEAP``, and a flags option its ``Masks`` as set.

        Raises
        ------
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getenvboolopt, BIYOS_getenvintopt,
        BIYOS_getenvdblopt, BIYOS_getenvstropt,
        BIYOS_getenvflgopt
        """
        option, kind = self._lookup(name)
        found = values.slots(kind)
        self._checked(_GETTERS[kind], option, *map(byref, found))
        return values.value(name, kind, found)

    def delopt(self, name: str) -> None:
        """Return an option to its default.

        Every model without its own value of the option then reads the
        default. Dropping an option the environment does not hold does
        nothing.

        Parameters
        ----------
        name
            The name of the option.

        Raises
        ------
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_delenvopt
        """
        option = self._option(name)
        self._checked(lib.BIYOS_delenvopt, option)

    def getoptver(self, name: str) -> Versions:
        """Read the versions that added, deprecated and retired an option.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        ver
            The three versions, each a string such as ``"0.1.0"``, or
            ``None`` for never.

        Raises
        ------
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getoptver
        """
        option = self._option(name)
        numbers = (c_integer(), c_integer(), c_integer())
        pointers = (byref(number) for number in numbers)
        self._checked(lib.BIYOS_getoptver, option, *pointers)
        return Versions(*(version_text(number.value) for number in numbers))

    def getoptrepl(self, name: str) -> str | None:
        """Read the option that replaces a deprecated one.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        repl
            The name of the replacing option, or ``None`` when the option
            is not deprecated.

        Raises
        ------
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getoptrepl
        """
        option = self._option(name)
        found = c_integer()
        self._checked(lib.BIYOS_getoptrepl, option, byref(found))
        if found.value == 0:
            return None
        return self._option_text(lib.BIYOS_getoptname, found.value)

    def getnopt(self) -> int:
        """Count the options.

        Their ids run from 1 to the count, and ``getoptname`` gives the
        name of each.

        Returns
        -------
        n
            The number of options.

        See Also
        --------
        BIYOS_getnopt
        """
        n = c_integer()
        self._checked(lib.BIYOS_getnopt, byref(n))
        return n.value

    def getoptname(self, opt: int) -> str:
        """Read the name of an option from its id.

        Parameters
        ----------
        opt
            The id of the option, from 1 to ``getnopt()``.

        Returns
        -------
        name
            The name, such as ``"maxtime"``.

        Raises
        ------
        TypeError
            When ``opt`` is not an int.
        OverflowError
            When ``opt`` does not fit in a C int.
        Error
            When no option has that id.

        See Also
        --------
        BIYOS_getoptname
        """
        option = integer("opt", opt)
        return self._option_text(lib.BIYOS_getoptname, option)

    def getoptdoc(self, name: str) -> str:
        """Read the one-line description of an option.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        doc
            The description, a sentence such as
            ``"Wall time limit in seconds."``.

        Raises
        ------
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getoptdoc
        """
        option = self._option(name)
        return self._option_text(lib.BIYOS_getoptdoc, option)

    def getoptscope(self, name: str) -> OptionScope:
        """Read whether a model may hold its own value of an option.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        scope
            ``OptionScope.MODEL`` when a model may hold its own value,
            ``OptionScope.ENV`` when only the environment holds one.

        Raises
        ------
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getoptscope
        """
        option = self._option(name)
        scope = c_integer()
        self._checked(lib.BIYOS_getoptscope, option, byref(scope))
        return OptionScope(scope.value)

    def getoptdflt(self, name: str) -> Scalar:
        """Read the default of an option.

        The default is the library's own, which a value set on the
        environment does not change.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        dflt
            The default, of the type the option's kind gives, as ``getopt``
            reads it on a fresh environment. An enum option gives a member
            of its class, such as ``Checking.CHEAP``.

        Raises
        ------
        TypeError
            When the option is a flags option, whose default parts
            `getoptflgdflt` gives.
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getoptbooldflt, BIYOS_getoptintdflt,
        BIYOS_getoptdbldflt, BIYOS_getoptstrdflt
        """
        option, kind = self._lookup(name)
        if kind == _capi.OPTKND_FLG:
            raise TypeError(
                f"option '{name}' is flags, whose default parts getoptflgdflt"
                " gives"
            )
        found = values.slots(kind)
        self._checked(_DEFAULTS[kind], option, *map(byref, found))
        return values.scalar(name, kind, found)

    def getoptflgdflt(self, name: str) -> Masks:
        """Read which parts of a flags option run by default.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        dflt
            The parts on by default and those off by default, as a
            ``Masks(on, off)``. A part in neither is decided during the
            solve.

        Raises
        ------
        TypeError
            When the option is not a flags option.
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getoptflgdflt
        """
        option, kind = self._lookup(name)
        if kind != _capi.OPTKND_FLG:
            held = _NOUNS[kind]
            raise TypeError(f"option '{name}' is {held}, which has no parts")
        masks = c_mask(), c_mask()
        self._checked(lib.BIYOS_getoptflgdflt, option, *map(byref, masks))
        return Masks(masks[0].value, masks[1].value)

    def getoptbnd(self, name: str) -> tuple[int, int] | tuple[Real, Real]:
        """Read the range an int or double option accepts.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        bnd
            The smallest and the largest value ``setopt`` accepts: two
            ``int`` for an int option, two ``float`` for a double option,
            where ``-inf`` and ``inf`` stand for no bound.

        Raises
        ------
        TypeError
            When the option is neither an int nor a double option. An enum
            option has values rather than a range.
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getoptintbnd, BIYOS_getoptdblbnd
        """
        option, kind = self._lookup(name)
        if kind not in _RANGED:
            held = _NOUNS[kind]
            raise TypeError(f"option '{name}' is {held}, which has no range")
        if kind == _capi.OPTKND_DBL:
            reals = c_real(), c_real()
            self._checked(lib.BIYOS_getoptdblbnd, option, *map(byref, reals))
            return reals[0].value, reals[1].value
        ints = c_integer(), c_integer()
        self._checked(lib.BIYOS_getoptintbnd, option, *map(byref, ints))
        return ints[0].value, ints[1].value

    def getoptval(self, name: str) -> list[tuple[IntEnum, str]]:
        """List the values an enum option accepts.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        val
            Each value as a pair ``(number, name)``, the number a member of
            the option's class, such as ``(Checking.FULL, "full")``.

        Raises
        ------
        TypeError
            When the option is not an enum option. The parts of a flags
            option are listed by `getoptflg`.
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getnoptval, BIYOS_getoptval
        """
        option, kind = self._lookup(name)
        if kind == _capi.OPTKND_FLG:
            raise TypeError(
                f"option '{name}' is flags, whose parts getoptflg lists"
            )
        if kind != _capi.OPTKND_ENUM:
            held = _NOUNS[kind]
            raise TypeError(f"option '{name}' is {held}, which has no values")
        member = ENUMS[name]
        found = self._choices(lib.BIYOS_getoptval, option, c_integer)
        return [(member(number), label) for number, label in found]

    def getoptflg(self, name: str) -> list[tuple[int, str]]:
        """List the parts of a flags option.

        Parameters
        ----------
        name
            The name of the option.

        Returns
        -------
        parts
            Each part as a pair ``(bit, name)``, the bit a mask with one bit
            set.

        Raises
        ------
        TypeError
            When the option is not a flags option.
        Error
            When the name is unknown.

        See Also
        --------
        BIYOS_getnoptval, BIYOS_getoptflg
        """
        option, kind = self._lookup(name)
        if kind != _capi.OPTKND_FLG:
            held = _NOUNS[kind]
            raise TypeError(f"option '{name}' is {held}, which has no parts")
        return self._choices(lib.BIYOS_getoptflg, option, c_mask)

    def addhook(
        self,
        hk: Callable[[Event], object],
        knd: EventKind,
        lvl: EventLevel,
    ) -> Index:
        """Add a hook on one kind of event at a lowest level.

        Parameters
        ----------
        hk
            A callable that takes one ``Event``. It runs on the thread that
            sent the event, and the event is valid only during the call.
        knd
            The kind of events.
        lvl
            The lowest level the hook receives.

        Returns
        -------
        idx
            The id of the hook, for ``delhook``.

        Raises
        ------
        TypeError
            When ``hk`` is not callable.
        Error
            When the kind or the level is unknown.

        See Also
        --------
        BIYOS_addenvhook
        """
        hk = checked_hook(hk)
        kind = integer("knd", knd)
        level = integer("lvl", lvl)
        idx = c_index()
        with self._busy():
            self._addhook(hk, kind, level, idx)
        return idx.value

    def delhook(self, idx: Index) -> None:
        """Remove a hook.

        Parameters
        ----------
        idx
            The id ``addhook`` gave.

        Raises
        ------
        Error
            When the environment has no hook of that id.

        See Also
        --------
        BIYOS_delenvhook
        """
        idx = integer("idx", idx)
        with self._busy():
            self._delhook(idx)

    def addfactor(self, name: str, solver: LinearSolver) -> None:
        """Register a linear solver under a name.

        The option ``la_ldl`` then selects it by that name. The
        environment keeps the solver until ``delfactor`` or until it closes.

        Parameters
        ----------
        name
            The name of the solver.
        solver
            The solver.

        Raises
        ------
        TypeError
            When ``name`` is not a str or ``solver`` not a ``LinearSolver``.
        Error
            When ``name`` is empty or another linear solver has that name.

        See Also
        --------
        BIYOS_addenvldl
        """
        key = text("name", name)
        table = checked_solver(solver)._filled()
        with self._busy():
            self._checked(lib.BIYOS_addenvldl, key, byref(table), None)
            self._factors[name] = solver

    def delfactor(self, name: str) -> None:
        """Remove a linear solver.

        Parameters
        ----------
        name
            The name ``addfactor`` registered it under.

        Raises
        ------
        TypeError
            When ``name`` is not a str.
        Error
            When no linear solver has that name, or it names a built-in
            solver such as ``lapack``.

        See Also
        --------
        BIYOS_delenvldl
        """
        key = text("name", name)
        with self._busy():
            self._checked(lib.BIYOS_delenvldl, key)
            self._factors.pop(name, None)

    def interrupt(self) -> None:
        """Ask the call running on the environment to stop.

        This is the one method another thread may call while a call runs on the
        environment or on one of its models, and no thread may close the
        environment while it runs. A long call stops where it checks its time
        limits, on a request made after it started, so one made between two
        calls stops neither. A ``KeyboardInterrupt`` raised in a hook makes the
        same request and is raised once the call returns.

        ``Model.solve`` and the file calls ``Model.read``, ``write``,
        ``readrepro`` and ``writerepro``, made from the main thread, make the
        same request when a SIGINT such as Ctrl-C lands during them, and the
        signal's handler runs once the call returns. Python's default handler
        raises ``KeyboardInterrupt``. Under ``asyncio.run`` on Python 3.11
        and later, asyncio's own handler runs instead. A solve stops early
        and its result reads ``Termination.STOP``. No reader or writer checks
        the request yet, so a file call runs to its end first. A call made
        from another thread gets no request. During the call the package
        holds the signal wakeup file descriptor, and it gives the previous
        one back after.

        Raises
        ------
        ValueError
            When the environment is closed.

        See Also
        --------
        BIYOS_interrupt
        """
        if not self._open():
            raise ValueError("the environment is closed")
        status = lib.BIYOS_interrupt(self._handle)
        check(self._handle, status, self._owners)

    def _addhook(
        self,
        hk: Callable[[Event], object],
        knd: int,
        lvl: int,
        idx: c_index,
    ) -> None:
        callback = self._hooks.callback
        out = byref(idx)
        key = self._hooks.add(hk)
        try:
            self._checked(lib.BIYOS_addenvhook, callback, key, knd, lvl, out)
        finally:
            self._hooks.settle(key, idx.value)

    def _delhook(self, idx: Index) -> None:
        self._checked(lib.BIYOS_delenvhook, idx)
        self._hooks.remove(idx)

    def _lookup(self, name: str) -> tuple[int, int]:
        option = self._option(name)
        kind = c_integer()
        self._checked(lib.BIYOS_getoptknd, option, byref(kind))
        return option, kind.value

    def _option(self, name: str) -> int:
        option = c_integer()
        self._checked(lib.BIYOS_getoptid, _name(name), byref(option))
        return option.value

    def _option_text(self, function: Callable[..., int], option: int) -> str:
        found = c_char_p()
        self._checked(function, option, byref(found))
        return (found.value or b"").decode()

    def _choices(
        self,
        function: Callable[..., int],
        option: int,
        slot: type[c_integer] | type[c_mask],
    ) -> list[tuple[int, str]]:
        n = c_index()
        self._checked(lib.BIYOS_getnoptval, option, byref(n))
        numbers = (slot * n.value)()
        names = (c_char_p * n.value)()
        self._checked(function, option, n.value, numbers, names)
        return [
            (number, (label or b"").decode())
            for number, label in zip(numbers, names)
        ]

    def _checked(
        self, function: Callable[..., int], *arguments: object
    ) -> None:
        with self._busy():
            if not self._open():
                raise ValueError("the environment is closed")
            self._run(function, self._handle, *arguments)

    @contextmanager
    def _busy(self) -> Iterator[None]:
        """Keep the environment allocated while the block runs.

        A close during the block reads as closed at once and frees when the
        last hold ends. Inside the block, before calling C, check ``_open()``
        and register the slot that will receive any handle the call creates;
        hold every other environment the call uses.
        """
        self._calls += 1
        try:
            yield
        finally:
            self._calls -= 1
            self._settle()

    def _run(self, function: Callable[..., int], *arguments: object) -> None:
        outer = self._relay.start()
        try:
            status = function(*arguments)
            self._settle()
        except BaseException:
            self._relay.restore(outer)
            raise
        self._relay.finish(status, outer)
        check(self._handle, status, self._owners)

    def _watched(self, function: Callable[..., int]) -> Callable[..., int]:
        return partial(watched, self._request, function)

    def _request(self) -> None:
        with self._lock:
            if self._free.alive:
                lib.BIYOS_interrupt(self._handle)

    def _open(self) -> bool:
        return self._free.alive and not self._closing

    def _arm(self) -> None:
        arguments = (self._lock, self._held, self._handle)
        self._free = weakref.finalize(self, _release, *arguments)

    def _settle(self) -> None:
        if self._relay.idle():
            self._drain()
        if self._calls == 0 and self._pending:
            self._dispose()

    def _drain(self) -> None:
        self._calls += 1
        try:
            for handles in self._held:
                handles.drain()
        finally:
            self._calls -= 1

    def _dispose(self) -> int:
        self._pending = False
        if self._free.detach() is None:
            return _capi.OK
        status = _release(self._lock, self._held, self._handle)
        if status == _capi.OK:
            self._hooks.clear()
            self._factors.clear()
        else:
            self._arm()
        return status
