const VariableBound{S} = MOI.ConstraintIndex{MOI.VariableIndex,S}

const FREE = MOI.Interval(-Inf, Inf)

function MOI.add_variables(opt::Optimizer, n::Int)
    none = C_NULL
    checked(opt, LibBiyos.BIYOS_addvar, opt.mdl, n, none, none, none, none)
    append!(opt.lower, fill(nothing, n))
    append!(opt.upper, fill(nothing, n))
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
    columns = column.(Ref(opt), xs)
    map = Vector{LibBiyos.BIYOS_index}(undef, length(opt.variables.indices))
    remove = () -> LibBiyos.BIYOS_delvarsp(opt.mdl, length(xs), columns, map)
    status = quietly(() -> guard(remove, opt.relay), opt.relay)
    if status == LibBiyos.BIYOS_ERR_INUSE
        throw(MOI.DeleteNotAllowed(first(xs), use_of(xs)))
    end
    check_status(opt, status)
    renumber!(opt, opt.variables, map)
    for x in xs
        mark!(opt, x, MOI.Interval{Float64}, nothing)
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
    ::Type{<:Bound},
)
    return true
end

function MOI.add_constraint(
    opt::Optimizer,
    x::MOI.VariableIndex,
    set::S,
) where {S<:Bound}
    MOI.throw_if_not_valid(opt, x)
    check_free(opt, x, S)
    write_bounds(opt, x, S, set)
    mark!(opt, x, S, S)
    return VariableBound{S}(x.value)
end

function MOI.delete(opt::Optimizer, c::VariableBound{S}) where {S<:Bound}
    MOI.throw_if_not_valid(opt, c)
    x = MOI.VariableIndex(c.value)
    write_bounds(opt, x, S, FREE)
    mark!(opt, x, S, nothing)
    return nothing
end

"""
    write_bounds(opt, x, S, set)

Give `x` the bounds of `set` on the sides a set of type `S` holds.
"""
function write_bounds(opt::Optimizer, x::MOI.VariableIndex, S, set)
    lb, ub = limits(set)
    lower = has_lower(S) ? Ref(lb) : C_NULL
    upper = has_upper(S) ? Ref(ub) : C_NULL
    setter = LibBiyos.BIYOS_setvarbndsp
    checked(opt, setter, opt.mdl, 1, Ref(column(opt, x)), lower, upper)
    return nothing
end

function mark!(opt::Optimizer, x::MOI.VariableIndex, S, held)
    if has_lower(S)
        opt.lower[x.value] = held
    end
    if has_upper(S)
        opt.upper[x.value] = held
    end
    return nothing
end

function check_free(opt::Optimizer, x::MOI.VariableIndex, S)
    lower = opt.lower[x.value]
    if has_lower(S) && lower !== nothing
        throw(MOI.LowerBoundAlreadySet{lower,S}(x))
    end
    upper = opt.upper[x.value]
    if has_upper(S) && upper !== nothing
        throw(MOI.UpperBoundAlreadySet{upper,S}(x))
    end
    return nothing
end

function MOI.is_valid(opt::Optimizer, c::VariableBound{S}) where {S<:Bound}
    if !holds(opt.variables, c.value)
        return false
    end
    if has_lower(S)
        return opt.lower[c.value] == S
    end
    return opt.upper[c.value] == S
end

function MOI.get(
    opt::Optimizer,
    ::MOI.NumberOfConstraints{MOI.VariableIndex,S},
) where {S<:Bound}
    return length(bounded(opt, S))
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ListOfConstraintIndices{MOI.VariableIndex,S},
) where {S<:Bound}
    return VariableBound{S}.(bounded(opt, S))
end

function bounded(opt::Optimizer, S)
    slots = has_lower(S) ? opt.lower : opt.upper
    return findall(==(S), slots)
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintFunction,
    c::VariableBound{<:Bound},
)
    MOI.throw_if_not_valid(opt, c)
    return MOI.VariableIndex(c.value)
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintSet,
    c::VariableBound{S},
) where {S<:Bound}
    MOI.throw_if_not_valid(opt, c)
    lb = Ref{Float64}()
    ub = Ref{Float64}()
    getter = LibBiyos.BIYOS_getvarbndsp
    checked(opt, getter, opt.mdl, 1, Ref(column(opt, c)), lb, ub)
    return set_of(S, lb[], ub[])
end

function MOI.set(
    opt::Optimizer,
    ::MOI.ConstraintSet,
    c::VariableBound{S},
    set::S,
) where {S<:Bound}
    MOI.throw_if_not_valid(opt, c)
    write_bounds(opt, MOI.VariableIndex(c.value), S, set)
    return nothing
end

function MOI.set(
    ::Optimizer,
    ::MOI.ConstraintFunction,
    ::VariableBound{<:Bound},
    ::MOI.VariableIndex,
)
    throw(MOI.SettingVariableIndexNotAllowed())
end
