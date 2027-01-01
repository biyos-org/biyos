from collections.abc import Callable, Sequence
from ctypes import Structure
from enum import IntEnum, IntFlag
from typing import Any, ClassVar, NamedTuple

from biyos._brick import Brick
from biyos._capi import GETFLG, FactorTable


class FactorFlag(IntFlag):
    """What a linear solver can do, as ``BIYOS_LDLFLG_`` numbers it.

    Attributes
    ----------
    INERTIA
        The counts of positive, negative and zero pivots are exact.
        They are those of the factorization, whose matrix is the given one up
        to rounding, so the sign of an eigenvalue near the rounding error is
        not decided.
    REENTRANT
        Instances may run at once on different threads.
    REPEATABLE
        The same matrix gives the same factor and solutions, to the bit, on
        the same number of threads.
    INVARIANT
        The same matrix gives the same factor and solutions, to the bit, on
        any number of threads.
    QUASIDEFINITE
        The solver factors a quasidefinite matrix without pivoting,
        following the expected signs.
    """

    INERTIA = 1
    REENTRANT = 2
    REPEATABLE = 4
    INVARIANT = 8
    QUASIDEFINITE = 16


class FactorClaim(IntEnum):
    """What a factor proves, as ``BIYOS_LDLCLM_`` numbers it.

    Attributes
    ----------
    NONE
        Nothing: the counts are not to be trusted.
    EXACT
        No pivot was changed: the factor is of the matrix given.
    PERTURBED
        The factor is of a nearby matrix, and its counts are not proved for
        the matrix given. ``perturbed`` of 0 says that no pivot was changed.
    """

    NONE = 0
    EXACT = 1
    PERTURBED = 2


class FactorReport(NamedTuple):
    """What a linear solver found when it factored a matrix.

    Attributes
    ----------
    claim
        What the factor proves. With ``FactorClaim.NONE`` the rest is
        ignored.
    positive
        The number of positive pivots, read with ``FactorFlag.INERTIA``.
    negative
        The number of negative pivots, read with ``FactorFlag.INERTIA``.
    zeros
        The rows of the zero pivots, each once, in any order.
    rank
        The rank of the factor.
    perturbed
        The number of pivots changed to keep going.
    delayed
        The number of pivots eliminated later than the analysis planned.
    """

    claim: FactorClaim = FactorClaim.NONE
    positive: int = 0
    negative: int = 0
    zeros: Sequence[int] = ()
    rank: int = 0
    perturbed: int = 0
    delayed: int = 0


def _hint(values: Any, n: int) -> list[Any] | None:
    return values[:n] if values else None


def _column(values: Sequence[float], n: int) -> Sequence[float]:
    if len(values) != n:
        raise ValueError(f"a solution must hold {n} values, not {len(values)}")
    return values


class LinearSolver(Brick):
    """A linear solver written in Python, for ``Env.addfactor``.

    A solver subclasses it and defines ``analyse``, ``factor`` and
    ``solve``, and ``improve`` when its pivot threshold can rise. One
    object serves every solve that selects it, one matrix at a time.

    Attributes
    ----------
    flags
        What the solver can do. None by default. ``REENTRANT`` is ignored,
        since one object serves every solve.
    improve
        A method the solver may define, taking no argument. It raises the
        pivot threshold for the next factor and returns True, or returns
        False when the threshold cannot go higher.
    """

    _table = FactorTable
    flags: ClassVar[FactorFlag] = FactorFlag(0)
    improve: Callable[[], bool]

    def __init__(self) -> None:
        super().__init__()
        self._n = 0
        self._entries = 0

    def analyse(
        self,
        n: int,
        cnt: list[int],
        row: list[int],
        sign: list[int] | None,
        pair: list[int] | None,
        order: list[int] | None,
        scale: list[float] | None,
    ) -> None:
        """Receive the pattern of the matrices to factor, and hints.

        Parameters
        ----------
        n
            The order of the matrices.
        cnt
            The number of entries of each column of the lower triangle, the
            diagonal first.
        row
            The rows of the entries, column after column, increasing.
        sign
            The sign, 1 or -1, each pivot is expected to have, or None.
        pair
            The row each row is expected to form a 2 by 2 pivot with, or
            -1; None when not given.
        order
            The order to eliminate the rows in, or None.
        scale
            A positive scaling of each row, or None.
        """
        raise NotImplementedError

    def factor(self, val: list[float]) -> FactorReport:
        """Factor the matrix with these values.

        Parameters
        ----------
        val
            The values of the entries, in the order of ``row``.

        Returns
        -------
        report
            What the factor found.
        """
        raise NotImplementedError

    def solve(self, rhs: list[list[float]]) -> Sequence[Sequence[float]]:
        """Solve with the factor.

        Parameters
        ----------
        rhs
            The right-hand sides, ``n`` values each.

        Returns
        -------
        x
            The solutions, one for each right-hand side, in the same order.
        """
        raise NotImplementedError

    def _built(self) -> Structure:
        table = super()._built()
        table.getflg = GETFLG(self._entry("getflg"))
        return table

    def _analyse(
        self,
        n: int,
        cnt: Any,
        row: Any,
        sign: Any,
        pair: Any,
        order: Any,
        scale: Any,
        inst: int | None,
    ) -> None:
        counts = cnt[:n]
        self._n, self._entries = n, sum(counts)
        hints = (_hint(sign, n), _hint(pair, n), _hint(order, n))
        rows = row[: self._entries]
        self.analyse(n, counts, rows, *hints, _hint(scale, n))

    def _factor(self, val: Any, rep: Any, inst: int | None) -> None:
        found = self.factor(val[: self._entries])
        if len(found.zeros) > self._n:
            raise ValueError(f"at most {self._n} zero pivots")
        record = rep.contents
        for k, row in enumerate(found.zeros):
            record.zeroidx[k] = row
        record.clm = found.claim
        record.npos, record.nneg = found.positive, found.negative
        record.nzero, record.rank = len(found.zeros), found.rank
        record.npert, record.ndelay = found.perturbed, found.delayed

    def _solve(self, nrhs: int, rhs: Any, inst: int | None) -> None:
        n = self._n
        given = [rhs[k * n : (k + 1) * n] for k in range(nrhs)]
        found = self.solve(given)
        if len(found) != nrhs:
            raise ValueError(f"solve must return {nrhs} solutions")
        for k, values in enumerate(found):
            for i, value in enumerate(_column(values, n)):
                rhs[k * n + i] = value

    def _improve(self, done: Any, inst: int | None) -> None:
        done[0] = 1 if self.improve() else 0

    def _getflg(self, flg: Any, data: int | None) -> None:
        flg[0] = int(self.flags)


def checked_solver(solver: LinearSolver) -> LinearSolver:
    if not isinstance(solver, LinearSolver):
        found = type(solver).__name__
        raise TypeError(f"solver must be a LinearSolver, not {found}")
    return solver
