from enum import IntEnum
from typing import NamedTuple


class Checking(IntEnum):
    """The values of the option ``checking``, as ``BIYOS_CHK_`` numbers
    them.

    Attributes
    ----------
    NONE
        No invariant check runs.
    CHEAP
        The checks that cost little run, such as finite values and
        dimensions. The default.
    FULL
        Every check runs, the costly ones included.
    """

    NONE = 1
    CHEAP = 2
    FULL = 3


class Differences(IntEnum):
    """The values of the option ``fd``, as ``BIYOS_FD_`` numbers them.

    Attributes
    ----------
    FORWARD
        Forward differences, one call more than the groups. The default.
    CENTRAL
        Central differences, two calls for each group, with a smaller
        error.
    """

    FORWARD = 1
    CENTRAL = 2


class Stopping(IntEnum):
    """The values of the option ``stopping``, as ``BIYOS_STOP_`` numbers
    them.

    Attributes
    ----------
    AUTO
        ``GAP`` for an LP whose variables are all continuous, ``KKT``
        otherwise. The default.
    KKT
        Feasibility, stationarity and complementarity at their
        tolerances, with the iteration and time limits.
    GAP
        Feasibility, stationarity, complementarity and the gap on the
        scale of the data, with the iteration and time limits. On an
        LP the gap is the distance between the primal and dual
        objectives. A tolerance not set defaults to 1e-8 relative with no
        absolute part.
    """

    AUTO = 1
    KKT = 2
    GAP = 3


class BarrierMode(IntEnum):
    """The values of the option ``ipm_bar_mode``, as
    ``BIYOS_BARMODE_`` numbers them.

    Attributes
    ----------
    ADAPTIVE
        An adaptive barrier rule falls back to a monotone decrease while
        the KKT error does not fall. The default.
    FREE
        An adaptive barrier rule sets every barrier parameter by its own
        rule.
    """

    ADAPTIVE = 1
    FREE = 2


class OptionSource(IntEnum):
    """Where the value a model reads of an option comes from, as
    ``BIYOS_OPTSRC_`` numbers them.

    Attributes
    ----------
    MODEL
        The model holds its own value of the option.
    ENV
        The model shares the value set on its environment.
    DEFAULT
        Neither the model nor its environment set the option, so it holds
        its default.
    """

    MODEL = 1
    ENV = 2
    DEFAULT = 3


class OptionScope(IntEnum):
    """Whether a model may hold its own value of an option, as
    ``BIYOS_OPTSCOPE_`` numbers them.

    Attributes
    ----------
    MODEL
        A model may hold its own value of the option.
    ENV
        The option is set on the environment only, and a model refuses it.
    """

    MODEL = 1
    ENV = 2


class Masks(NamedTuple):
    """The value of a flags option: the parts forced on and those forced off.

    Each part is a bit of its option's group. A part in neither mask keeps
    its default, and ``Masks(0, 0)`` is the default value of every flags
    option. `Env.getoptflgdflt` also returns a ``Masks``: the parts on and
    off by default.
    """

    on: int
    off: int


ENUMS: dict[str, type[IntEnum]] = {
    "checking": Checking,
    "fd": Differences,
    "stopping": Stopping,
    "ipm_bar_mode": BarrierMode,
}
