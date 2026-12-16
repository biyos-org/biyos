from collections.abc import Callable
from ctypes import Structure, sizeof
from typing import Any, ClassVar, NoReturn

from biyos._capi import ERR_BRICK
from biyos._error import Error, reraise


class Brick:
    """The base of a brick written in Python.

    A role subclasses it with the C table of the role in ``_table``, a
    ``ctypes`` structure whose first field is ``size``, and with a converter
    ``_<field>`` for each function of the table. A converter turns the C
    arguments into Python ones and calls the method of the brick. A brick
    then subclasses the role and defines the methods it implements; a
    function whose method is missing is left null in the table.

    A method that returns normally gives 0 to the library. One that raises
    gives -1, and the call that ran it fails with ``BIYOS_ERR_BRICK``; the
    exception is kept and raised again as the cause of that error.
    """

    _table: ClassVar[type[Structure]]

    def __init__(self) -> None:
        self._cause: BaseException | None = None
        self._made: Structure | None = None

    def _filled(self) -> Structure:
        if self._made is None:
            self._made = self._built()
        return self._made

    def _built(self) -> Structure:
        table = self._table(size=sizeof(self._table))
        for entry in self._table._fields_[1:]:
            field, kind = entry[0], entry[1]
            if callable(getattr(self, field, None)):
                setattr(table, field, kind(self._entry(field)))
        return table

    def _entry(self, field: str) -> Callable[..., int]:
        convert = getattr(self, f"_{field}")
        return lambda *arguments: self._guarded(convert, arguments)

    def _guarded(
        self, convert: Callable[..., None], arguments: tuple[Any, ...]
    ) -> int:
        try:
            convert(*arguments)
        except BaseException as error:
            self._cause = error
            return -1
        return 0

    def _raise(self, error: Error) -> NoReturn:
        cause, self._cause = self._cause, None
        reraise(error, cause if error.code == ERR_BRICK else None)
