from collections.abc import Sequence
from enum import Enum
from math import isinf, isnan
from typing import Any, SupportsIndex, TypeGuard, cast

from biyos._capi import inf
from biyos._convert.integers import integer
from biyos._convert.numbers import Index, Real
from biyos._model.operators import Operator
from biyos._model.printer import printed, printed_condition


def _number(value: object) -> TypeGuard[int | Real]:
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def _term(value: object) -> TypeGuard["Term"]:
    return _number(value) or isinstance(value, Operand)


def _no_repeat(value: object) -> None:
    if isinstance(value, Sequence):
        found = type(value).__name__
        raise TypeError(f"an expression multiplies a number, not {found}")


class Operand:
    """A variable or an expression: what arithmetic applies to.

    ``Variable`` and ``Expression`` are operands, and a list may hold both.
    An operand is never built directly: ``addvar`` and arithmetic return it.
    ``Expression`` lists the operators.
    """

    __slots__ = ()

    def __init__(self) -> None:
        raise TypeError("an operand is a Variable or an Expression")

    def __add__(self, other: "Term") -> "Expression":
        """Return the sum of two operands.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        expr
            The expression ``self + other``.
        """
        if not _term(other):
            return NotImplemented
        return _sum(self, other, 1.0)

    def __radd__(self, other: Real) -> "Expression":
        """Return the sum of a number and the operand.

        Parameters
        ----------
        other
            A number.

        Returns
        -------
        expr
            The expression ``other + self``.
        """
        if not _number(other):
            return NotImplemented
        return _shifted(self, 1.0, other)

    def __sub__(self, other: "Term") -> "Expression":
        """Return the difference of two operands.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        expr
            The expression ``self - other``.
        """
        if not _term(other):
            return NotImplemented
        return _sum(self, other, -1.0)

    def __rsub__(self, other: Real) -> "Expression":
        """Return the difference of a number and the operand.

        Parameters
        ----------
        other
            A number.

        Returns
        -------
        expr
            The expression ``other - self``.
        """
        if not _number(other):
            return NotImplemented
        return _shifted(self, -1.0, other)

    def __mul__(self, other: "Term") -> "Expression":
        """Return the product of two operands.

        A number scales the operand, so its terms stay linear or quadratic.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        expr
            The expression ``self * other``.

        Raises
        ------
        TypeError
            When ``other`` is a sequence, which Python would repeat.
        """
        _no_repeat(other)
        if _number(other):
            return _shifted(self, float(other), 0.0)
        if not isinstance(other, Operand):
            return NotImplemented
        return Operation(Operator.PRODUCT, (self, other), (1.0,))

    def __rmul__(self, other: Real) -> "Expression":
        """Return the product of a number and the operand.

        Parameters
        ----------
        other
            A number.

        Returns
        -------
        expr
            The expression ``other * self``.

        Raises
        ------
        TypeError
            When ``other`` is a sequence, which Python would repeat.
        """
        _no_repeat(other)
        if not _number(other):
            return NotImplemented
        return _shifted(self, float(other), 0.0)

    def __truediv__(self, other: "Term") -> "Expression":
        """Return the quotient of two operands.

        Dividing by a number multiplies by its inverse, so the operand's
        terms stay linear or quadratic.

        Parameters
        ----------
        other
            An expression, a variable or a nonzero number.

        Returns
        -------
        expr
            The expression ``self / other``.

        Raises
        ------
        ZeroDivisionError
            When ``other`` is the number 0.
        """
        if _number(other):
            return _shifted(self, 1.0 / float(other), 0.0)
        if not isinstance(other, Operand):
            return NotImplemented
        return Operation(Operator.DIVISION, (self, other), ())

    def __rtruediv__(self, other: Real) -> "Expression":
        """Return the quotient of a number and the operand.

        Parameters
        ----------
        other
            A number.

        Returns
        -------
        expr
            The expression ``other / self``.
        """
        if not _number(other):
            return NotImplemented
        return Operation(Operator.DIVISION, (_constant(other), self), ())

    def __pow__(self, other: "Term") -> "Expression":
        """Return the operand raised to a power.

        Parameters
        ----------
        other
            An expression, a variable or a number. A number gives a
            constant power.

        Returns
        -------
        expr
            The expression ``self ** other``.
        """
        if _number(other):
            power = (float(other),)
            return Operation(Operator.CONSTANT_POWER, (self,), power)
        if not isinstance(other, Operand):
            return NotImplemented
        return Operation(Operator.POWER, (self, other), ())

    def __rpow__(self, other: Real) -> "Expression":
        """Return a number raised to the operand.

        Parameters
        ----------
        other
            A number.

        Returns
        -------
        expr
            The expression ``other ** self``.
        """
        if not _number(other):
            return NotImplemented
        return Operation(Operator.POWER, (_constant(other), self), ())

    def __neg__(self) -> "Expression":
        """Return the negation of the operand.

        Returns
        -------
        expr
            The expression ``-self``.
        """
        return Operation(Operator.NEGATION, (self,), ())

    def __abs__(self) -> "Expression":
        """Return the absolute value of the operand.

        Returns
        -------
        expr
            The expression ``abs(self)``.
        """
        return Operation(Operator.ABS, (self,), ())

    def __le__(self, other: "Term") -> "Comparison":
        """Return the constraint that the operand is at most another.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        con
            The constraint ``self - other <= 0``, or ``self <= other`` when
            ``other`` is a number.

        Raises
        ------
        TypeError
            When ``other`` is of another type.
        ValueError
            When ``other`` is NaN, or a number that leaves no value, such as
            ``-inf``.
        """
        return _compared(self, other, ComparisonSense.LESS_EQUAL)

    def __ge__(self, other: "Term") -> "Comparison":
        """Return the constraint that the operand is at least another.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        con
            The constraint ``self - other >= 0``, or ``self >= other`` when
            ``other`` is a number.

        Raises
        ------
        TypeError
            When ``other`` is of another type.
        ValueError
            When ``other`` is NaN, or a number that leaves no value, such as
            ``inf``.
        """
        return _compared(self, other, ComparisonSense.GREATER_EQUAL)

    def __lt__(self, other: "Term") -> "Comparison":
        """Return the comparison that the operand is below another.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        con
            The comparison ``self < other``, which a condition takes.

        Raises
        ------
        TypeError
            When ``other`` is of another type.
        ValueError
            When ``other`` is NaN or infinite.
        """
        return _compared(self, other, ComparisonSense.LESS)

    def __gt__(self, other: "Term") -> "Comparison":
        """Return the comparison that the operand is above another.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        con
            The comparison ``self > other``, which a condition takes.

        Raises
        ------
        TypeError
            When ``other`` is of another type.
        ValueError
            When ``other`` is NaN or infinite.
        """
        return _compared(self, other, ComparisonSense.GREATER)

    def __eq__(self, other: object) -> Any:
        """Return the constraint that the operand equals another.

        ``==`` with a value of another type gives False, as Python does.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        con
            The constraint ``self - other == 0``, or ``self == other`` when
            ``other`` is a number.

        Raises
        ------
        ValueError
            When ``other`` is NaN or infinite.
        """
        if not _term(other):
            return NotImplemented
        same = _same(self, other)
        return _compared(self, other, ComparisonSense.EQUAL, same)

    def __ne__(self, other: object) -> Any:
        """Return the comparison that the operand differs from another.

        ``!=`` with a value of another type gives True, as Python does.

        Parameters
        ----------
        other
            An expression, a variable or a number.

        Returns
        -------
        con
            The comparison ``self != other``, which a condition takes.

        Raises
        ------
        ValueError
            When ``other`` is NaN or infinite.
        """
        if not _term(other):
            return NotImplemented
        same = _same(self, other)
        return _compared(self, other, ComparisonSense.NOT_EQUAL, same)

    def _key(self) -> tuple[object, Index] | None:
        return None


Term = Operand | int | Real


class Expression(Operand):
    """An expression in the variables of a model, built by arithmetic.

    An expression is a tree: an operator of ``Operator`` applied to its operands
    (expressions, variables or constants) with the values the operator takes, as
    ``Model.addnode`` takes them. ``+``, ``-``, ``*``, ``/``, ``**``, unary
    ``-`` and ``abs`` on a ``Variable`` or an ``Expression``, with ``int`` and
    ``float`` on either side, give a new expression and leave the operands
    unchanged. An operand of any other type, ``bool`` included, raises
    ``TypeError``.

    A model checks an expression only when it takes it, so a variable of another
    model or a view made before a deletion raises ``ValueError`` then.
    """

    __slots__ = ("_args", "_op", "_values")

    def __init__(
        self,
        op: Operator,
        args: tuple[Operand, ...],
        values: tuple[Real, ...],
    ) -> None:
        self._op = op
        self._args = args
        self._values = values

    def __repr__(self) -> str:
        """Return the expression as it is written.

        Each variable reads ``x[i]``, by its index, and parentheses appear
        only where precedence needs them, as in ``(x[0] + 1)*x[1]``.

        Returns
        -------
        text
            The formula of the expression, such as ``x[0]**2 + 3*x[1]``.
        """
        return printed(self)


class Operation(Expression):
    __slots__ = ()


class Piecewise(Expression):
    __slots__ = ("_idx", "_pwl")

    def __init__(self, pwl: SupportsIndex, idx: Index, arg: Operand) -> None:
        super().__init__(Operator.PIECEWISE_LINEAR, (arg,), ())
        self._pwl = pwl
        self._idx = idx


class IfElse(Operation):
    __slots__ = ("_cond",)

    def __init__(
        self, cond: "Comparison | Condition", a: Operand, b: Operand
    ) -> None:
        super().__init__(Operator.IF, (a, b), ())
        self._cond = cond


class Logical:
    """A comparison or a condition: what logic applies to.

    ``Comparison`` and ``Condition`` are logicals, and a list may hold both.
    A logical is never built directly: comparisons and ``&``, ``|`` and ``~``
    return it. ``Comparison`` and ``Condition`` list the operators.
    """

    __slots__ = ()

    def __init__(self) -> None:
        raise TypeError("a logical is a Comparison or a Condition")

    def __and__(self, other: "Comparison | Condition") -> "Condition":
        """Return the condition that both hold.

        Parameters
        ----------
        other
            A comparison or a condition.

        Returns
        -------
        cond
            The condition ``self & other``.
        """
        if not isinstance(other, Logical):
            return NotImplemented
        return _joined(Operator.AND, self, other)

    def __or__(self, other: "Comparison | Condition") -> "Condition":
        """Return the condition that one or both hold.

        Parameters
        ----------
        other
            A comparison or a condition.

        Returns
        -------
        cond
            The condition ``self | other``.
        """
        if not isinstance(other, Logical):
            return NotImplemented
        return _joined(Operator.OR, self, other)

    def __invert__(self) -> "Condition":
        """Return the condition that this one does not hold.

        Returns
        -------
        cond
            The condition ``~self``.
        """
        return _joined(Operator.NOT, self)


class ComparisonSense(Enum):
    """The senses of comparisons, each valued by its operator.

    Attributes
    ----------
    LESS_EQUAL
        The left side is at most the right side.
    GREATER_EQUAL
        The left side is at least the right side.
    EQUAL
        The two sides are equal.
    LESS
        The left side is below the right side.
    GREATER
        The left side is above the right side.
    NOT_EQUAL
        The two sides differ.
    """

    LESS_EQUAL = "<="
    GREATER_EQUAL = ">="
    EQUAL = "=="
    LESS = "<"
    GREATER = ">"
    NOT_EQUAL = "!="


class Comparison(Logical):
    """A comparison of two operands.

    ``<=``, ``>=`` and ``==`` between expressions, variables and numbers give a
    comparison, which ``Model.addcon`` takes. With an operand on each side it
    bounds their difference by 0, and with a number on one side it bounds the
    other side by the number, so ``x <= 3`` and ``3 >= x`` are the same
    constraint. The sides and the sense are ``lhs``, ``rhs`` and ``sense``, and
    ``repr`` writes the comparison as a formula. A number always lands in
    ``rhs``, since Python hands ``3 >= x`` to ``x`` as ``x <= 3``. ``<``, ``>``
    and ``!=`` give comparisons only a condition takes, since a constraint is
    closed: ``Model.addcon`` refuses ``x < 1`` and takes ``~(x >= 1)``.

    ``==`` between two variables is true when both name one variable of one
    model, and ``!=`` is its negation, so variables serve as keys of
    dictionaries and sets. Any other comparison has no truth value:
    ``if x + 1 == y`` raises ``TypeError``, as does a chained ``0 <= x <= 1``.
    """

    __slots__ = ("_body", "_lb", "_lhs", "_rhs", "_same", "_sense", "_ub")

    def __init__(
        self,
        lhs: Operand,
        sense: ComparisonSense,
        rhs: Operand | Real,
        body: Operand,
        lb: Real,
        ub: Real,
        same: bool | None = None,
    ) -> None:
        self._lhs = lhs
        self._sense = sense
        self._rhs = rhs
        self._body = body
        self._lb = lb
        self._ub = ub
        self._same = same

    @property
    def lhs(self) -> Operand:
        """The operand on the left."""
        return self._lhs

    @property
    def rhs(self) -> Operand | Real:
        """The operand on the right, or the number as a ``float``."""
        return self._rhs

    @property
    def sense(self) -> ComparisonSense:
        """The operator between the two sides."""
        return self._sense

    def __repr__(self) -> str:
        """Return the comparison as a formula.

        Each side prints as an ``Expression`` prints, a number included, so
        ``x[0] <= 2`` reads back as itself.

        Returns
        -------
        text
            The two sides around the operator.
        """
        return _formula(self._lhs, self._sense, self._rhs)

    def __bool__(self) -> bool:
        """Return whether ``==`` or ``!=`` between two variables holds.

        Returns
        -------
        same
            For ``==`` between two variables, whether both name one variable
            of one model, and for ``!=`` whether they name two.

        Raises
        ------
        TypeError
            For ``<=``, ``>=``, ``<`` and ``>``, and for ``==`` and ``!=``
            with an expression or a number on a side, since such a
            comparison is part of a model, not a test.
        """
        if self._same is None:
            raise TypeError(
                "a comparison is a constraint and has no truth value"
            )
        if self._sense is ComparisonSense.NOT_EQUAL:
            return not self._same
        return self._same

    def _refuse_open(self) -> None:
        negated = _NEGATED.get(self._sense)
        if negated is None:
            return
        condition = _formula(self._lhs, negated, self._rhs)
        raise ValueError(
            f"addcon refuses {self!r}, since a constraint is closed; "
            f"~({condition}) adds it as a condition"
        )

    def _node(self) -> Expression:
        if not isinstance(self._rhs, Operand) and isinf(self._rhs):
            raise ValueError(f"a condition refuses the bound {self._rhs}")
        operator = Operator[self._sense.name]
        return Operation(operator, (self._lhs, _operand(self._rhs)), ())


class Condition(Logical):
    """A logical combination of comparisons.

    ``&``, ``|`` and ``~`` on comparisons and conditions give a condition,
    ``Operator.AND``, ``Operator.OR`` or ``Operator.NOT`` of its operands,
    which ``Model.addcon`` takes as a constraint with bounds 1 and 1. Python
    cannot overload ``and``, ``or`` and ``not``, and ``&`` and ``|`` bind
    more tightly than a comparison, so each comparison takes parentheses:
    ``(x <= 1) | (y >= 2)``. An expression has no ``&``, so ``x <= 1 & y``
    raises ``TypeError``. A condition has no truth value, and ``repr``
    writes it as a formula.
    """

    __slots__ = ("_args", "_op")

    def __init__(
        self, op: Operator, args: tuple["Comparison | Condition", ...]
    ) -> None:
        self._op = op
        self._args = args

    @property
    def operator(self) -> Operator:
        """The operator, ``AND``, ``OR`` or ``NOT``."""
        return self._op

    @property
    def operands(self) -> tuple["Comparison | Condition", ...]:
        """The comparisons and conditions the operator takes."""
        return self._args

    def __repr__(self) -> str:
        """Return the condition as a formula.

        Each comparison prints in parentheses, so
        ``(x[0] <= 1) | (x[1] >= 2)`` reads back as itself.

        Returns
        -------
        text
            The operands around ``&`` and ``|``, or after ``~``.
        """
        return printed_condition(self)

    def __bool__(self) -> bool:
        """Refuse a truth value.

        Raises
        ------
        TypeError
            Always, since a condition is part of a model, not a test.
        """
        raise TypeError("a condition has no truth value")


_SIDES = {
    ComparisonSense.LESS_EQUAL: (False, True),
    ComparisonSense.GREATER_EQUAL: (True, False),
    ComparisonSense.EQUAL: (True, True),
    ComparisonSense.LESS: (False, True),
    ComparisonSense.GREATER: (True, False),
    ComparisonSense.NOT_EQUAL: (True, True),
}

_NEGATED = {
    ComparisonSense.LESS: ComparisonSense.GREATER_EQUAL,
    ComparisonSense.GREATER: ComparisonSense.LESS_EQUAL,
    ComparisonSense.NOT_EQUAL: ComparisonSense.EQUAL,
}


def _joined(op: Operator, *args: Logical) -> Condition:
    return Condition(op, cast("tuple[Comparison | Condition, ...]", args))


def _formula(lhs: Operand, sense: ComparisonSense, rhs: Operand | Real) -> str:
    return f"{printed(lhs)} {sense.value} {printed(_operand(rhs))}"


def _constant(value: Real) -> Expression:
    return Operation(Operator.CONSTANT, (), (float(value),))


def _shifted(term: Operand, weight: Real, shift: Real) -> Expression:
    return Operation(Operator.SUM, (term,), (float(shift), weight))


def _sum(left: Operand, right: "Term", sign: Real) -> Expression:
    if isinstance(right, Operand):
        return Operation(Operator.SUM, (left, right), (0.0, 1.0, sign))
    return _shifted(left, 1.0, sign * float(right))


def _same(left: Operand, right: "Term") -> bool | None:
    if not isinstance(right, Operand):
        return None
    mine = left._key()
    theirs = right._key()
    if mine is None or theirs is None:
        return None
    return mine == theirs


def _bound(value: Real, lower: bool, upper: bool) -> Real:
    closed = (lower and value > 0) or (upper and value < 0)
    if isnan(value) or (isinf(value) and closed):
        raise ValueError(f"a comparison refuses the bound {value}")
    return value


def _compared(
    left: Operand,
    right: object,
    sense: ComparisonSense,
    same: bool | None = None,
) -> Comparison:
    if not _term(right):
        found = type(right).__name__
        raise TypeError(f"an expression compares with a number, not {found}")
    lower, upper = _SIDES[sense]
    body: Operand = left
    bound = 0.0
    rhs: Operand | Real = right
    if isinstance(right, Operand):
        body = _sum(left, right, -1.0)
    else:
        finite = sense in _NEGATED
        bound = _bound(float(right), lower or finite, upper or finite)
        rhs = bound
    lb = bound if lower else -inf
    ub = bound if upper else inf
    return Comparison(left, sense, rhs, body, lb, ub, same)


def _operand(value: object) -> Operand:
    if isinstance(value, Operand):
        return value
    if _number(value):
        return _constant(value)
    found = type(value).__name__
    raise TypeError(
        f"an operand must be an expression or a number, not {found}"
    )


def _apply(op: Operator, *args: Term) -> Expression:
    return Operation(op, tuple(map(_operand, args)), ())


def exp(x: Term) -> Expression:
    """Return the exponential of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``exp(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.EXP, x)


def log(x: Term) -> Expression:
    """Return the natural logarithm of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``log(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.LOG, x)


def sqrt(x: Term) -> Expression:
    """Return the square root of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``sqrt(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.SQRT, x)


def sin(x: Term) -> Expression:
    """Return the sine of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``sin(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.SIN, x)


def cos(x: Term) -> Expression:
    """Return the cosine of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``cos(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.COS, x)


def tan(x: Term) -> Expression:
    """Return the tangent of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``tan(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.TAN, x)


def asin(x: Term) -> Expression:
    """Return the arc sine of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``asin(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.ASIN, x)


def acos(x: Term) -> Expression:
    """Return the arc cosine of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``acos(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.ACOS, x)


def atan(x: Term) -> Expression:
    """Return the arc tangent of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``atan(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.ATAN, x)


def atan2(y: Term, x: Term) -> Expression:
    """Return the angle of the point ``(x, y)``.

    The angle lies in ``(-pi, pi]``. A zero counts as ``+0`` whatever
    its sign, so the angle is ``pi`` on the whole negative ``x`` axis
    and 0 at the origin.

    Parameters
    ----------
    y
        The ordinate, an expression, a variable or a number.
    x
        The abscissa, an expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``atan2(y, x)``.

    Raises
    ------
    TypeError
        When ``y`` or ``x`` is of another type.
    """
    return _apply(Operator.ATAN2, y, x)


def sinh(x: Term) -> Expression:
    """Return the hyperbolic sine of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``sinh(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.SINH, x)


def cosh(x: Term) -> Expression:
    """Return the hyperbolic cosine of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``cosh(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.COSH, x)


def tanh(x: Term) -> Expression:
    """Return the hyperbolic tangent of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``tanh(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.TANH, x)


def asinh(x: Term) -> Expression:
    """Return the inverse hyperbolic sine of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``asinh(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.ASINH, x)


def acosh(x: Term) -> Expression:
    """Return the inverse hyperbolic cosine of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``acosh(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.ACOSH, x)


def atanh(x: Term) -> Expression:
    """Return the inverse hyperbolic tangent of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``atanh(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.ATANH, x)


def erf(x: Term) -> Expression:
    """Return the error function of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``erf(x)``.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.ERF, x)


def entropy(x: Term) -> Expression:
    """Return the entropy of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``x * log(x)``, 0 at 0.

    Raises
    ------
    TypeError
        When ``x`` is of another type.
    """
    return _apply(Operator.ENTROPY, x)


def signpow(x: Term, p: Real) -> Expression:
    """Return the sign power of an operand.

    Parameters
    ----------
    x
        An expression, a variable or a number.
    p
        The exponent, a positive number.

    Returns
    -------
    expr
        The expression ``sign(x) * abs(x) ** p``.

    Raises
    ------
    TypeError
        When ``x`` or ``p`` is of another type.
    """
    if not _number(p):
        raise TypeError(f"p must be a number, not {type(p).__name__}")
    power = (float(p),)
    return Operation(Operator.SIGN_POWER, (_operand(x),), power)


def piecewise(p: SupportsIndex, x: Term) -> Expression:
    """Return a piecewise linear function applied to an operand.

    Parameters
    ----------
    p
        The pwl, a ``PiecewiseLinear`` or its index. The model that takes
        the expression checks that it names one of its pwls.
    x
        An expression, a variable or a number.

    Returns
    -------
    expr
        The expression ``p(x)``.

    Raises
    ------
    TypeError
        When ``p`` has no integer index or ``x`` is of another type.

    See Also
    --------
    Model.addpwl
    """
    idx = integer("p", p)
    return Piecewise(p, idx, _operand(x))


def max(x: Term, y: Term, *rest: Term) -> Expression:
    """Return the largest of two or more operands.

    Parameters
    ----------
    x, y, *rest
        Expressions, variables or numbers.

    Returns
    -------
    expr
        The expression ``max(x, y, *rest)``.

    Raises
    ------
    TypeError
        When an operand is of another type.
    """
    return _apply(Operator.MAX, x, y, *rest)


def min(x: Term, y: Term, *rest: Term) -> Expression:
    """Return the smallest of two or more operands.

    Parameters
    ----------
    x, y, *rest
        Expressions, variables or numbers.

    Returns
    -------
    expr
        The expression ``min(x, y, *rest)``.

    Raises
    ------
    TypeError
        When an operand is of another type.
    """
    return _apply(Operator.MIN, x, y, *rest)


def ifelse(cond: Comparison | Condition, a: Term, b: Term) -> Expression:
    """Return the expression that picks between two operands by a condition.

    The expression is ``a`` where ``cond`` holds and ``b`` elsewhere, and
    so are its derivatives. Both branches are evaluated, and the one not
    taken never reaches the value, so ``ifelse(x >= 0, sqrt(x), 0)`` is 0
    at ``x = -1``. The model that takes the expression refuses a
    comparison with an infinite bound in ``cond``, as ``Model.addcon``
    refuses it in a condition.

    Parameters
    ----------
    cond
        A comparison or a condition, such as ``x[0] >= x[1]`` or
        ``(x[0] <= 1) | (x[1] >= 2)``.
    a
        The operand where ``cond`` holds, an expression, a variable or a
        number.
    b
        The operand where ``cond`` does not hold, an expression, a
        variable or a number.

    Returns
    -------
    expr
        The expression ``ifelse(cond, a, b)``, ``Operator.IF`` of its
        operands.

    Raises
    ------
    TypeError
        When ``cond`` is not a comparison or a condition, or ``a`` or
        ``b`` is of another type.
    """
    if not isinstance(cond, Logical):
        found = type(cond).__name__
        raise TypeError(
            f"cond must be a comparison or a condition, not {found}"
        )
    return IfElse(cond, _operand(a), _operand(b))
