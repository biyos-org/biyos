const Row{F,S} = MOI.ConstraintIndex{F,S}

function MOI.supports_constraint(::Optimizer, ::Type{<:Scalar}, ::Type{<:Bound})
    return true
end

function MOI.add_constraint(
    opt::Optimizer,
    f::F,
    set::S,
) where {F<:Scalar,S<:Bound}
    check_row(opt, f, S)
    fun = Ref{LibBiyos.BIYOS_index}()
    checked(opt, LibBiyos.BIYOS_addfun, opt.mdl, 1, fun)
    load(opt, fun[], f)
    lb, ub = limits(set)
    adder = LibBiyos.BIYOS_addcon
    checked(opt, adder, opt.mdl, 1, fun, Ref(lb), Ref(ub), C_NULL)
    push!(opt.rows, (F, S))
    return Row{F,S}(only(add!(opt.constraints, 1)))
end

function check_row(opt::Optimizer, f::F, S) where {F<:Scalar}
    constant = MOI.constant(f)
    if !iszero(constant)
        throw(MOI.ScalarFunctionConstantNotZero{Float64,F,S}(constant))
    end
    check_variables(opt, f)
    return nothing
end

MOI.delete(opt::Optimizer, c::Row{<:Scalar,<:Bound}) = MOI.delete(opt, [c])

function MOI.delete(opt::Optimizer, cs::Vector{<:Row{<:Scalar,<:Bound}})
    if isempty(cs)
        return nothing
    end
    for c in cs
        MOI.throw_if_not_valid(opt, c)
    end
    n = length(cs)
    cons = row.(Ref(opt), cs)
    funs = Vector{LibBiyos.BIYOS_index}(undef, n)
    none = C_NULL
    checked(opt, LibBiyos.BIYOS_getconsp, opt.mdl, n, cons, funs, none, none)
    map = Vector{LibBiyos.BIYOS_index}(undef, length(opt.constraints.indices))
    checked(opt, LibBiyos.BIYOS_delconsp, opt.mdl, n, cons, map)
    renumber!(opt, opt.constraints, map)
    checked(opt, LibBiyos.BIYOS_delfunsp, opt.mdl, n, funs, none)
    return nothing
end

function MOI.is_valid(opt::Optimizer, c::Row{F,S}) where {F<:Scalar,S<:Bound}
    return holds(opt.constraints, c.value) && opt.rows[c.value] == (F, S)
end

function MOI.get(
    opt::Optimizer,
    ::MOI.NumberOfConstraints{F,S},
) where {F<:Scalar,S<:Bound}
    return length(rows_of(opt, F, S))
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ListOfConstraintIndices{F,S},
) where {F<:Scalar,S<:Bound}
    return Row{F,S}.(rows_of(opt, F, S))
end

function rows_of(opt::Optimizer, F, S)
    return filter(i -> opt.rows[i] == (F, S), opt.constraints.indices)
end

function MOI.get(opt::Optimizer, ::MOI.ListOfConstraintTypesPresent)
    present = Set{Tuple{Type,Type}}(opt.rows[opt.constraints.indices])
    for S in unique(opt.lower)
        if S !== nothing
            push!(present, (MOI.VariableIndex, S))
        end
    end
    for S in unique(opt.upper)
        if S !== nothing
            push!(present, (MOI.VariableIndex, S))
        end
    end
    return collect(present)
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintFunction,
    c::Row{F,S},
) where {F<:Scalar,S<:Bound}
    MOI.throw_if_not_valid(opt, c)
    fun, _, _ = read_row(opt, c)
    return function_of(opt, fun, F)
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintSet,
    c::Row{F,S},
) where {F<:Scalar,S<:Bound}
    MOI.throw_if_not_valid(opt, c)
    _, lb, ub = read_row(opt, c)
    return set_of(S, lb, ub)
end

function MOI.set(
    opt::Optimizer,
    ::MOI.ConstraintFunction,
    c::Row{F,S},
    f::F,
) where {F<:Scalar,S<:Bound}
    MOI.throw_if_not_valid(opt, c)
    check_row(opt, f, S)
    fun, _, _ = read_row(opt, c)
    checked(opt, LibBiyos.BIYOS_clrfunsp, opt.mdl, 1, Ref(fun))
    load(opt, fun, f)
    return nothing
end

function MOI.set(
    opt::Optimizer,
    ::MOI.ConstraintSet,
    c::Row{F,S},
    set::S,
) where {F<:Scalar,S<:Bound}
    MOI.throw_if_not_valid(opt, c)
    lb, ub = limits(set)
    setter = LibBiyos.BIYOS_setconbndsp
    checked(opt, setter, opt.mdl, 1, Ref(row(opt, c)), Ref(lb), Ref(ub))
    return nothing
end

function MOI.modify(
    opt::Optimizer,
    c::Row{<:Scalar,<:Bound},
    change::MOI.ScalarCoefficientChange,
)
    MOI.throw_if_not_valid(opt, c)
    fun, _, _ = read_row(opt, c)
    set_linear(opt, fun, change)
    return nothing
end

function MOI.modify(
    opt::Optimizer,
    c::Row{Quadratic,<:Bound},
    change::MOI.ScalarQuadraticCoefficientChange,
)
    MOI.throw_if_not_valid(opt, c)
    fun, _, _ = read_row(opt, c)
    set_quadratic(opt, fun, change)
    return nothing
end

function read_row(opt::Optimizer, c::Row)
    fun = Ref{LibBiyos.BIYOS_index}()
    lb = Ref{Float64}()
    ub = Ref{Float64}()
    getter = LibBiyos.BIYOS_getconsp
    checked(opt, getter, opt.mdl, 1, Ref(row(opt, c)), fun, lb, ub)
    return fun[], lb[], ub[]
end
