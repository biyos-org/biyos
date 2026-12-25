const VariableSet{S} = MOI.ConstraintIndex{MOI.VariableIndex,S}

function MOI.add_variables(opt::Optimizer, n::Int)
    none = C_NULL
    checked(opt, LibBiyos.BIYOS_addvar, opt.mdl, n, none, none, none, none)
    for sets in sets_of(opt)
        append!(sets, fill(nothing, n))
    end
    return MOI.VariableIndex.(add!(opt.variables, n))
end

MOI.add_variable(opt::Optimizer) = only(MOI.add_variables(opt, 1))

MOI.delete(opt::Optimizer, x::MOI.VariableIndex) = MOI.delete(opt, [x])

function MOI.delete(opt::Optimizer, xs::Vector{MOI.VariableIndex})
    if isempty(xs)
        return nothing
    end
    for x in xs
        MOI.throw_if_not_valid(opt, x)
    end
    check_unpinned(opt, xs)
    columns = column.(Ref(opt), xs)
    map = Vector{LibBiyos.BIYOS_index}(undef, length(opt.variables.indices))
    remove = () -> LibBiyos.BIYOS_delvarsp(opt.mdl, length(xs), columns, map)
    status = quietly(() -> guard(remove, opt.relay), opt.relay)
    if status == LibBiyos.BIYOS_ERR_INUSE
        throw(MOI.DeleteNotAllowed(first(xs), use_of(xs)))
    end
    check_status(opt, status)
    renumber!(opt, opt.variables, map)
    for sets in sets_of(opt), x in xs
        sets[x.value] = nothing
    end
    return nothing
end

function use_of(xs)
    used = length(xs) == 1 ? "it" : "it or another variable of the list"
    return "a nonlinear expression or the NLP block uses $used"
end

function MOI.get(opt::Optimizer, ::MOI.NumberOfVariables)
    return length(opt.variables.indices)
end

function MOI.get(opt::Optimizer, ::MOI.ListOfVariableIndices)
    return MOI.VariableIndex.(opt.variables.indices)
end

function MOI.is_valid(opt::Optimizer, x::MOI.VariableIndex)
    return holds(opt.variables, x.value)
end

function MOI.supports_constraint(
    ::Optimizer,
    ::Type{MOI.VariableIndex},
    ::Type{<:Domain},
)
    return true
end

function MOI.add_constraint(
    opt::Optimizer,
    x::MOI.VariableIndex,
    set::S,
) where {S<:Domain}
    MOI.throw_if_not_valid(opt, x)
    check_free(opt, x, S)
    hold(opt, x, S, set)
    return VariableSet{S}(x.value)
end

function check_free(opt::Optimizer, x::MOI.VariableIndex, S::Type{<:Bound})
    lower = opt.lower[x.value]
    if has_lower(S) && lower !== nothing
        throw(MOI.LowerBoundAlreadySet{typeof(lower),S}(x))
    end
    upper = opt.upper[x.value]
    if has_upper(S) && upper !== nothing
        throw(MOI.UpperBoundAlreadySet{typeof(upper),S}(x))
    end
    return nothing
end

check_free(::Optimizer, ::MOI.VariableIndex, ::Type{<:Kind}) = nothing

function MOI.delete(opt::Optimizer, c::VariableSet{S}) where {S<:Domain}
    MOI.throw_if_not_valid(opt, c)
    hold(opt, MOI.VariableIndex(c.value), S, nothing)
    return nothing
end

"""
    hold(opt, x, S, set)

Make `set` the set of type `S` of the variable `x`, which has none when it is
`nothing`. biyos is written first, so a refusal leaves the sets as they were.
"""
function hold(opt::Optimizer, x::MOI.VariableIndex, S::Type{<:Bound}, set)
    lower = has_lower(S) ? set : opt.lower[x.value]
    upper = has_upper(S) ? set : opt.upper[x.value]
    write_bounds(opt, x, lower, upper, opt.binary[x.value])
    opt.lower[x.value] = lower
    opt.upper[x.value] = upper
    return nothing
end

function hold(opt::Optimizer, x::MOI.VariableIndex, ::Type{MOI.Integer}, set)
    if opt.binary[x.value] === nothing
        set_kind(opt, x, kind_of(set))
    end
    opt.integer[x.value] = set
    return nothing
end

function hold(opt::Optimizer, x::MOI.VariableIndex, ::Type{MOI.ZeroOne}, set)
    if set === nothing
        set_kind(opt, x, kind_of(opt.integer[x.value]))
    end
    write_bounds(opt, x, opt.lower[x.value], opt.upper[x.value], set)
    opt.binary[x.value] = set
    return nothing
end

"""
    write_bounds(opt, x, lower, upper, binary)

Give `x` the bounds of its sets `lower` and `upper`, met with `[0, 1]` when it
has the set `binary`.
"""
function write_bounds(
    opt::Optimizer,
    x::MOI.VariableIndex,
    lower,
    upper,
    binary,
)
    lb = first(limits(lower))
    ub = last(limits(upper))
    if binary === nothing
        set_bounds(opt, x, lb, ub)
    else
        set_binary(opt, x, max(lb, 0.0), min(ub, 1.0))
    end
    return nothing
end

"""
    set_binary(opt, x, lb, ub)

Make `x` binary with bounds inside `[0, 1]`, or integer while they cross. biyos
refuses a binary variable with a bound outside `[0, 1]`, hence the order.
"""
function set_binary(opt::Optimizer, x::MOI.VariableIndex, lb, ub)
    if lb > ub
        set_kind(opt, x, LibBiyos.BIYOS_VARKND_INT)
        set_bounds(opt, x, lb, ub)
    else
        set_bounds(opt, x, lb, ub)
        set_kind(opt, x, LibBiyos.BIYOS_VARKND_BIN)
    end
    return nothing
end

function set_bounds(opt::Optimizer, x::MOI.VariableIndex, lb, ub)
    setter = LibBiyos.BIYOS_setvarbndsp
    checked(opt, setter, opt.mdl, 1, Ref(column(opt, x)), Ref(lb), Ref(ub))
    return nothing
end

function set_kind(opt::Optimizer, x::MOI.VariableIndex, knd)
    setter = LibBiyos.BIYOS_setvarkndsp
    held = Ref{LibBiyos.BIYOS_int}(knd)
    checked(opt, setter, opt.mdl, 1, Ref(column(opt, x)), held)
    return nothing
end

function has_integers(opt::Optimizer)
    return any(!isnothing, opt.integer) || any(!isnothing, opt.binary)
end

kind_of(::Nothing) = LibBiyos.BIYOS_VARKND_CONT

kind_of(::MOI.Integer) = LibBiyos.BIYOS_VARKND_INT

function MOI.is_valid(opt::Optimizer, c::VariableSet{S}) where {S<:Domain}
    return holds(opt.variables, c.value) && sets_of(opt, S)[c.value] isa S
end

sets_of(opt::Optimizer) = (opt.lower, opt.upper, opt.integer, opt.binary)

sets_of(opt::Optimizer, S::Type{<:Bound}) = has_lower(S) ? opt.lower : opt.upper

sets_of(opt::Optimizer, ::Type{MOI.Integer}) = opt.integer

sets_of(opt::Optimizer, ::Type{MOI.ZeroOne}) = opt.binary

function MOI.get(
    opt::Optimizer,
    ::MOI.NumberOfConstraints{MOI.VariableIndex,S},
) where {S<:Domain}
    return length(variables_in(opt, S))
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ListOfConstraintIndices{MOI.VariableIndex,S},
) where {S<:Domain}
    return VariableSet{S}.(variables_in(opt, S))
end

function variables_in(opt::Optimizer, S)
    return findall(set -> set isa S, sets_of(opt, S))
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintFunction,
    c::VariableSet{<:Domain},
)
    MOI.throw_if_not_valid(opt, c)
    return MOI.VariableIndex(c.value)
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintSet,
    c::VariableSet{S},
) where {S<:Domain}
    MOI.throw_if_not_valid(opt, c)
    return sets_of(opt, S)[c.value]
end

function MOI.set(
    opt::Optimizer,
    ::MOI.ConstraintSet,
    c::VariableSet{S},
    set::S,
) where {S<:Domain}
    MOI.throw_if_not_valid(opt, c)
    hold(opt, MOI.VariableIndex(c.value), S, set)
    return nothing
end

function MOI.set(
    ::Optimizer,
    ::MOI.ConstraintFunction,
    ::VariableSet{<:Domain},
    ::MOI.VariableIndex,
)
    throw(MOI.SettingVariableIndexNotAllowed())
end
