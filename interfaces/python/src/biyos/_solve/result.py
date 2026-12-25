import weakref
from collections.abc import Callable, Sequence
from ctypes import byref, c_size_t, create_string_buffer
from functools import partial
from os import PathLike, fspath
from typing import TYPE_CHECKING, NoReturn, SupportsIndex, overload

from biyos._capi import lib
from biyos._convert.arrays import counted, picked
from biyos._convert.handles import Handles
from biyos._convert.integers import integer
from biyos._convert.numbers import Index, Offset, Real, c_integer, c_real
from biyos._convert.text import text
from biyos._env.held import Held
from biyos._model.blocks import (
    Block,
    Constraint,
    Constraints,
    Many,
    One,
    Selection,
    Variable,
    Variables,
    View,
)
from biyos._model.selection import chosen
from biyos._solve.criterion import Criterion, CriterionKind, Verdict
from biyos._solve.status import Claim, Fit, ResultStatus, Termination

if TYPE_CHECKING:
    from biyos._model.model import Model


class Result(Held):
    """The result of a solve, as ``Model.solve`` returns.

    A result never changes. It outlives its model: a change to the model or
    its close leaves the result as it was. It keeps the environment of its
    model, and closing the environment closes it. It is closed by ``close``,
    on leaving a ``with`` block, or when it is collected. Using it once
    closed raises ``ValueError``, and closing it again does nothing.

    Indices are those of the model as solved. A view or a block of the model
    passes until a deletion from the model.

    See Also
    --------
    BIYOS_solve, BIYOS_freeres
    """

    _noun = "result"
    _freer = "BIYOS_freeres"

    def __enter__(self) -> "Result":
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.close()

    def __copy__(self) -> NoReturn:
        raise TypeError("a result cannot be copied")

    def __deepcopy__(self, memo: dict[int, object]) -> NoReturn:
        self.__copy__()

    def close(self) -> None:
        """Free the result.

        Using it afterwards raises ``ValueError``, and closing it again does
        nothing. Closed during one of its own calls or while its environment
        delivers an event, it reads as closed at once and is freed when the
        outermost call returns. Such a deferred close never raises.

        Raises
        ------
        Error
            When the free is refused. The result then stays open.

        See Also
        --------
        BIYOS_freeres
        """
        with self._env._busy():
            self._release()

    def gettrm(self) -> Termination:
        """Return why the solve stopped.

        Returns
        -------
        trm
            The termination.

        See Also
        --------
        BIYOS_getrestrm
        """
        return Termination(self._read(lib.BIYOS_getrestrm))

    def getprim(self) -> ResultStatus:
        """Return the status of the primal point.

        Returns
        -------
        sts
            The status.

        See Also
        --------
        BIYOS_getresprim
        """
        return ResultStatus(self._read(lib.BIYOS_getresprim))

    def getdual(self) -> ResultStatus:
        """Return the status of the dual point: the row and bound multipliers.

        Returns
        -------
        sts
            The status, where feasible means feasible for the dual problem.

        See Also
        --------
        BIYOS_getresdual
        """
        return ResultStatus(self._read(lib.BIYOS_getresdual))

    def getclm(self) -> Claim:
        """Return what the solve proved.

        Returns
        -------
        clm
            The claim.

        See Also
        --------
        BIYOS_getresclm
        """
        return Claim(self._read(lib.BIYOS_getresclm))

    def getfit(self) -> Fit:
        """Return whether the integers of the answer fit the model as given.

        Returns
        -------
        fit
            The fit.

        See Also
        --------
        BIYOS_getresfit
        """
        return Fit(self._read(lib.BIYOS_getresfit))

    def getobj(self) -> Real:
        """Return the objective value.

        Returns
        -------
        val
            The value of the objective at the primal point, NaN when the
            result has none.

        See Also
        --------
        BIYOS_getresobj
        """
        val = c_real()
        self._checked(lib.BIYOS_getresobj, byref(val))
        return val.value

    def getbnd(self) -> Real:
        """Return the bound the solve proved on the objective.

        Returns
        -------
        val
            The bound: no point that meets every bound and constraint of
            the model exactly has a better objective. ``-inf`` when
            minimising and ``inf`` when maximising if the solve proved
            none, and the other way round when propagation, presolve or a
            tree search that found no point proved that none meets the
            model exactly.

        See Also
        --------
        BIYOS_getresbnd
        """
        val = c_real()
        self._checked(lib.BIYOS_getresbnd, byref(val))
        return val.value

    def getnnode(self) -> Offset:
        """Return the number of nodes a tree search solved.

        Returns
        -------
        n
            The number of nodes, 0 when no tree search ran.

        See Also
        --------
        BIYOS_getnresnode
        """
        return self._read(lib.BIYOS_getnresnode)

    @overload
    def getx(self, var: One[Variable]) -> Real: ...

    @overload
    def getx(self, var: Many[Variable, Variables]) -> list[Real]: ...

    def getx(self, var: Selection[Variable, Variables]) -> Real | list[Real]:
        """Read the primal point.

        A binary or integer variable takes an integer. Each value is NaN when
        the primal status is ``ResultStatus.NONE``.

        Parameters
        ----------
        var
            The variables, in any order, any of them more than once. With one
            index or view, the result is a scalar.

        Returns
        -------
        val
            The value of each.

        Raises
        ------
        ValueError
            When a view or a block is of another model, or of the model after
            a deletion from it.
        Error
            When an index is not that of a variable of the model as solved.

        See Also
        --------
        BIYOS_getresxsp
        BIYOS_getresxrg
        """
        return self._values("BIYOS_getresx", Variables, "var", var)

    @overload
    def getconmul(self, con: One[Constraint]) -> Real: ...

    @overload
    def getconmul(self, con: Many[Constraint, Constraints]) -> list[Real]: ...

    def getconmul(
        self, con: Selection[Constraint, Constraints]
    ) -> Real | list[Real]:
        """Read the multipliers of constraints.

        A multiplier is positive when its lower bound binds and negative when
        its upper bound does, for either sense of the objective. Each is NaN
        when the dual status is ``ResultStatus.NONE``.

        Parameters
        ----------
        con
            The constraints, in any order, any of them more than once. With
            one index or view, the result is a scalar.

        Returns
        -------
        val
            The multiplier of each.

        Raises
        ------
        ValueError
            When a view or a block is of another model, or of the model after
            a deletion from it.
        Error
            When an index is not that of a constraint of the model as solved.

        See Also
        --------
        BIYOS_getresconmulsp
        BIYOS_getresconmulrg
        """
        return self._values("BIYOS_getresconmul", Constraints, "con", con)

    @overload
    def getvarmul(self, var: One[Variable]) -> Real: ...

    @overload
    def getvarmul(self, var: Many[Variable, Variables]) -> list[Real]: ...

    def getvarmul(
        self, var: Selection[Variable, Variables]
    ) -> Real | list[Real]:
        """Read the multipliers of the bounds of variables.

        A multiplier is positive when the lower bound binds and negative when
        the upper bound does, for either sense of the objective. After a tree
        search the bound can be one the search set. Each is NaN when the dual
        status is ``ResultStatus.NONE``.

        Parameters
        ----------
        var
            The variables, in any order, any of them more than once. With one
            index or view, the result is a scalar.

        Returns
        -------
        val
            The multiplier of each.

        Raises
        ------
        ValueError
            When a view or a block is of another model, or of the model after
            a deletion from it.
        Error
            When an index is not that of a variable of the model as solved.

        See Also
        --------
        BIYOS_getresvarmulsp
        BIYOS_getresvarmulrg
        """
        return self._values("BIYOS_getresvarmul", Variables, "var", var)

    def getntest(self) -> Index:
        """Return the number of stopping tests in the report.

        Returns
        -------
        n
            The number of tests.

        See Also
        --------
        BIYOS_getnrestest
        """
        return self._read(lib.BIYOS_getnrestest)

    def gettest(self, idx: Index) -> Criterion:
        """Read a stopping test of the report.

        The report lists the tests of the preset the solve ran, in its order. A model
        with a complement whose two bounds differ and are not both infinite adds the
        test ``strong`` after ``complementarity``. A tree search lists its own tests
        instead: ``optgap``, ``nodes`` and ``deadline``.

        Parameters
        ----------
        idx
            The index of the test, from 0 to ``getntest() - 1``.

        Returns
        -------
        test
            The test.

        Raises
        ------
        Error
            When ``idx`` is not that of a test of the result.

        See Also
        --------
        BIYOS_getrestest, BIYOS_getrestestname
        """
        idx = integer("idx", idx)
        kind, verdict = c_integer(), c_integer()
        values = [c_real() for _ in range(5)]
        reals = [byref(value) for value in values]
        read = lib.BIYOS_getrestest
        self._checked(read, idx, byref(kind), byref(verdict), *reals)
        return Criterion(
            self._name(idx),
            CriterionKind(kind.value),
            Verdict(verdict.value),
            *(value.value for value in values),
        )

    def writesol(self, path: str | PathLike[str]) -> None:
        """Write the AMPL solution file of the result.

        The file is made or replaced. It answers the NL file the model was
        read from, until a variable, constraint or complement is added or
        deleted, and otherwise the NL file ``Model.write`` writes for the
        model with ``FileFormat.NL``: the duals of its rows and the values
        of its variables in that file's order, and the termination as
        AMPL's ``solve_result_num``. A dual is the multiplier
        of a constraint times 1 for a minimisation and -1 for a maximisation,
        the derivative of the optimal objective with respect to the
        constraint's bound.

        The model must not have changed since the solve. Every call that
        sets, adds, deletes, clears or attaches something on it changes it,
        even one that leaves it as it was: names, starts, options and hooks
        count. A call that raises may count too, unless it is refused as busy
        or read-only. A call that only reads the model does not.

        Parameters
        ----------
        path
            The path of the file.

        Raises
        ------
        TypeError
            When ``path`` is not a str or a path.
        ValueError
            When ``path`` holds a null character or cannot be encoded as
            UTF-8, or the result or its model is closed.
        Error
            When the model has changed since the solve, the file cannot be
            written, or the model holds a part NL cannot carry or a
            complementarity constraint.

        Notes
        -----
        Ctrl-C during the call is described in ``Env.interrupt``.

        See Also
        --------
        BIYOS_writesol
        """
        name = text("path", fspath(path))
        model = self._living()
        writer = self._env._watched(lib.BIYOS_writesol)
        with self._env._busy(), model._entered():
            self._run(writer, model._handle, name)

    def _begin(self, model: "Model") -> None:
        self._start(model._env)
        self._model = weakref.ref(model)
        self._gen = model._gen
        self._sizes = {
            Variables: model.getnvar(),
            Constraints: model.getncon(),
        }

    def _handles(self) -> Handles:
        return self._env._results

    def _owner(self, idx: object) -> "Model | None":
        model = self._model()
        if not isinstance(idx, (View, Block)) or model is None:
            return model
        return self._solved()

    def _living(self) -> "Model":
        model = self._model()
        if model is None:
            raise ValueError("the model is closed")
        return model

    def _solved(self) -> "Model":
        model = self._living()
        if model._gen != self._gen:
            raise ValueError("the result predates a deletion from its model")
        return model

    def _read(self, function: Callable[..., int]) -> int:
        with self._entered():
            found: int = function(self._handle)
        return found

    def _name(self, idx: Index) -> str:
        function = lib.BIYOS_getrestestname
        size = c_size_t()
        self._checked(function, idx, 0, None, byref(size))
        buffer = create_string_buffer(size.value + 1)
        self._checked(function, idx, len(buffer), buffer, byref(size))
        return buffer.value.decode()

    def _values(
        self,
        stem: str,
        family: type[Block[View]],
        name: str,
        idx: SupportsIndex | Sequence[SupportsIndex] | Block[View],
    ) -> Real | list[Real]:
        one, n = counted(idx)
        owner = self._owner(idx)
        rows = picked(owner, family, name, idx)
        ranged = partial(self._ranged, family)
        found = (c_real * n)()
        self._checked(*chosen(owner, stem, family, name, rows, ranged), found)
        return found[0] if one else list(found)

    def _ranged(
        self,
        family: type[Block[View]],
        function: Callable[..., int],
        start: Index,
        stop: Index,
    ) -> None:
        if not 0 <= start <= stop <= self._sizes[family]:
            self._checked(function, start, stop, None)


def solved(model: "Model", solve: Callable[..., int]) -> Result:
    result = Result.__new__(Result)
    with model._env._busy():
        result._begin(model)
        result._make(model._evaluate, solve)
    result._hold()
    return result
