from enum import IntEnum
from typing import NamedTuple

from biyos._convert.numbers import Real


class CriterionKind(IntEnum):
    """The kinds of stopping tests, as ``BIYOS_TESTKND_`` numbers them.

    Attributes
    ----------
    CONVERGENCE
        A convergence test. A solution is claimed only when every one
        holds.
    LIMIT
        A limit test, such as the iteration limit. One that holds stops
        the solve, which then claims nothing unless every convergence test
        held as well, or a tree search has an incumbent.
    DETECTION
        A detection test, such as the infeasibility certificate. One that
        holds stops the solve with a termination status of its own, and
        the claim says what it proved.
    """

    CONVERGENCE = 1
    LIMIT = 2
    DETECTION = 3


class Verdict(IntEnum):
    """The verdict of a stopping test, as ``BIYOS_VRD_`` numbers it.

    Attributes
    ----------
    PASSED
        The test held: a convergence test met its tolerance, or a limit was
        reached.
    FAILED
        The test was checked and did not hold.
    SKIPPED
        The test was not checked, and its numbers are NaN.
    """

    PASSED = 1
    FAILED = 2
    SKIPPED = 3


class Criterion(NamedTuple):
    """A stopping test of the report of a result.

    A convergence test holds when ``value`` is at most ``threshold``, which
    it draws from ``absolute``, ``relative`` and ``scale``. A number the test
    does not have is NaN.

    Attributes
    ----------
    name
        Its name, such as ``"feasibility"``.
    kind
        Its kind.
    verdict
        Its verdict.
    value
        The value it measured.
    scale
        The scale its relative tolerance applies to.
    absolute
        Its absolute tolerance.
    relative
        Its relative tolerance.
    threshold
        Its threshold.
    """

    name: str
    kind: CriterionKind
    verdict: Verdict
    value: Real
    scale: Real
    absolute: Real
    relative: Real
    threshold: Real
