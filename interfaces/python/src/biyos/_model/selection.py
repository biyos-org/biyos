from collections.abc import Callable, Sequence
from ctypes import sizeof
from typing import TYPE_CHECKING, SupportsIndex, TypeAlias

from biyos._capi import lib
from biyos._convert.arrays import indices_of, sequence, span_of
from biyos._convert.integers import integer
from biyos._convert.numbers import Index, c_index
from biyos._model.blocks import Block, View

if TYPE_CHECKING:
    from biyos._model.model import Model

_INT_MAX = 2 ** (8 * sizeof(c_index) - 1) - 1

Chosen: TypeAlias = tuple[Callable[..., int], Index, object]
Ranged: TypeAlias = Callable[[Callable[..., int], Index, Index], None]


def chosen(
    owner: "Model | None",
    call: str,
    family: type[Block[View]],
    name: str,
    idx: Sequence[SupportsIndex] | Block[View],
    ranged: Ranged | None = None,
) -> Chosen:
    span = span_of(owner, family, name, sequence(name, idx))
    if span is None:
        n = len(idx)
        indices = indices_of(owner, family, name, idx, n)
        return getattr(lib, f"{call}sp"), n, indices
    start = integer(f"the start of {name}", span.start)
    stop = integer(f"the stop of {name}", min(start + len(span), _INT_MAX))
    function = getattr(lib, f"{call}rg")
    if ranged is not None:
        ranged(function, start, stop)
    return function, start, stop
