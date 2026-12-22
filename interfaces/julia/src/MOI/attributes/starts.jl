"""
    Starts(index, setter, getter, remover, read, write)

The entry points that hold the starts of one family, the item of an MOI index,
and the maps from a biyos start to its MOI value and back.
"""
struct Starts
    index::Function
    setter::Function
    getter::Function
    remover::Function
    read::Function
    write::Function
end

const PRIMAL_STARTS = Starts(
    column,
    LibBiyos.BIYOS_setvarstartsp,
    LibBiyos.BIYOS_getvarstartsp,
    LibBiyos.BIYOS_delvarstartsp,
    identity,
    identity,
)

const DUAL_STARTS = Starts(
    row,
    LibBiyos.BIYOS_setconmulstartsp,
    LibBiyos.BIYOS_getconmulstartsp,
    LibBiyos.BIYOS_delconmulstartsp,
    row_dual,
    row_multiplier,
)

function MOI.supports(
    ::Optimizer,
    ::MOI.VariablePrimalStart,
    ::Type{MOI.VariableIndex},
)
    return true
end

function MOI.supports(
    ::Optimizer,
    ::MOI.ConstraintDualStart,
    ::Type{<:Row{<:Scalar,<:Bound}},
)
    return true
end

function MOI.get(
    opt::Optimizer,
    ::MOI.VariablePrimalStart,
    x::MOI.VariableIndex,
)
    return start_of(opt, PRIMAL_STARTS, x)
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintDualStart,
    c::Row{<:Scalar,<:Bound},
)
    return start_of(opt, DUAL_STARTS, c)
end

function MOI.set(
    opt::Optimizer,
    ::MOI.VariablePrimalStart,
    x::MOI.VariableIndex,
    start::Union{Nothing,Real},
)
    set_start(opt, PRIMAL_STARTS, x, start)
    return nothing
end

function MOI.set(
    opt::Optimizer,
    ::MOI.ConstraintDualStart,
    c::Row{<:Scalar,<:Bound},
    start::Union{Nothing,Real},
)
    set_start(opt, DUAL_STARTS, c, start)
    return nothing
end

function start_of(opt::Optimizer, family::Starts, index)
    MOI.throw_if_not_valid(opt, index)
    start = only(starts_of(opt, family, [family.index(opt, index)]))
    return isnan(start) ? nothing : family.read(start)
end

function set_start(opt::Optimizer, family::Starts, index, start::Real)
    MOI.throw_if_not_valid(opt, index)
    item = Ref(family.index(opt, index))
    value = Ref(Float64(family.write(start)))
    checked(opt, family.setter, opt.mdl, 1, item, value)
    return nothing
end

function set_start(opt::Optimizer, family::Starts, index, ::Nothing)
    MOI.throw_if_not_valid(opt, index)
    checked(opt, family.remover, opt.mdl, 1, Ref(family.index(opt, index)))
    return nothing
end

function starts_of(opt::Optimizer, family::Starts, items)
    n = length(items)
    starts = Vector{Float64}(undef, n)
    checked(opt, family.getter, opt.mdl, n, items, starts)
    return starts
end

function has_starts(opt::Optimizer, family::Starts, items)
    return any(!isnan, starts_of(opt, family, items))
end
