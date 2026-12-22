const VariableBound{S} = MOI.ConstraintIndex{MOI.VariableIndex,S}

function MOI.add_variables(opt::Optimizer, n::Int)
    none = C_NULL
    checked(opt, LibBiyos.BIYOS_addvar, opt.mdl, n, none, none, none, none)
    first = length(opt.lower) + 1
    append!(opt.lower, fill(nothing, n))
    append!(opt.upper, fill(nothing, n))
    return MOI.VariableIndex.(first:length(opt.lower))
end

MOI.add_variable(opt::Optimizer) = only(MOI.add_variables(opt, 1))

MOI.get(opt::Optimizer, ::MOI.NumberOfVariables) = length(opt.lower)

function MOI.get(opt::Optimizer, ::MOI.ListOfVariableIndices)
    return MOI.VariableIndex.(1:length(opt.lower))
end

function MOI.is_valid(opt::Optimizer, x::MOI.VariableIndex)
    return 1 <= x.value <= length(opt.lower)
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
    lb, ub = limits(set)
    lower = has_lower(S) ? Ref(lb) : C_NULL
    upper = has_upper(S) ? Ref(ub) : C_NULL
    setter = LibBiyos.BIYOS_setvarbndsp
    checked(opt, setter, opt.mdl, 1, Ref(column(x)), lower, upper)
    if has_lower(S)
        opt.lower[x.value] = S
    end
    if has_upper(S)
        opt.upper[x.value] = S
    end
    return VariableBound{S}(x.value)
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
    if !(1 <= c.value <= length(opt.lower))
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
    checked(opt, getter, opt.mdl, 1, Ref(column(c)), lb, ub)
    return set_of(S, lb[], ub[])
end

function MOI.set(
    ::Optimizer,
    ::MOI.ConstraintFunction,
    ::VariableBound{<:Bound},
    ::MOI.VariableIndex,
)
    throw(MOI.SettingVariableIndexNotAllowed())
end
