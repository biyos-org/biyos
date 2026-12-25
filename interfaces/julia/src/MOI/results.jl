function MOI.get(opt::Optimizer, attr::MOI.ObjectiveValue)
    MOI.check_result_index_bounds(opt, attr)
    val = Ref{Float64}()
    checked(opt, LibBiyos.BIYOS_getresobj, opt.res, val)
    return val[]
end

function MOI.get(opt::Optimizer, attr::MOI.ObjectiveBound)
    if opt.res == C_NULL
        throw(MOI.GetAttributeNotAllowed(attr, "no solve has given a result"))
    end
    val = Ref{Float64}()
    checked(opt, LibBiyos.BIYOS_getresbnd, opt.res, val)
    return val[]
end

function MOI.get(opt::Optimizer, ::MOI.NodeCount)
    return Int64(LibBiyos.BIYOS_getnresnode(opt.res))
end

function MOI.get(opt::Optimizer, attr::MOI.VariablePrimal, x::MOI.VariableIndex)
    MOI.check_result_index_bounds(opt, attr)
    MOI.throw_if_not_valid(opt, x)
    val = Ref{Float64}()
    checked(opt, LibBiyos.BIYOS_getresxsp, opt.res, 1, Ref(column(opt, x)), val)
    return val[]
end

function MOI.get(
    opt::Optimizer,
    attr::MOI.ConstraintPrimal,
    c::MOI.ConstraintIndex,
)
    MOI.check_result_index_bounds(opt, attr)
    MOI.throw_if_not_valid(opt, c)
    return MOI.Utilities.get_fallback(opt, attr, c)
end

function MOI.get(
    opt::Optimizer,
    attr::MOI.ConstraintDual,
    c::Row{<:Form,<:Bound},
)
    MOI.check_result_index_bounds(opt, attr)
    MOI.throw_if_not_valid(opt, c)
    val = Ref{Float64}()
    reader = LibBiyos.BIYOS_getresconmulsp
    checked(opt, reader, opt.res, 1, Ref(row(opt, c)), val)
    return row_dual(val[])
end

function MOI.get(
    opt::Optimizer,
    attr::MOI.ConstraintDual,
    c::VariableSet{S},
) where {S<:Bound}
    MOI.check_result_index_bounds(opt, attr)
    MOI.throw_if_not_valid(opt, c)
    val = Ref{Float64}()
    reader = LibBiyos.BIYOS_getresvarmulsp
    checked(opt, reader, opt.res, 1, Ref(column(opt, c)), val)
    return bound_dual(S, val[])
end

function MOI.get(::Optimizer, attr::MOI.ConstraintDual, ::Complement)
    throw(MOI.UnsupportedAttribute(attr, "a complement has no multiplier"))
end

"""
    row_dual(multiplier)

The MOI dual of a constraint from its biyos multiplier. biyos makes
`∇(s f) = Jᵀλ + z` with `s` the sense, and MOI's dual of a minimization makes
`∇f = Jᵀy`, of a maximization `∇f = -Jᵀy`, so `y = λ` under either sense.
"""
row_dual(multiplier) = multiplier

"""
    row_multiplier(dual)

The biyos multiplier of a constraint from its MOI dual, the inverse of
[`row_dual`](@ref).
"""
row_multiplier(dual) = dual

"""
    bound_dual(S, multiplier)

The MOI dual of the bound `S` of a variable. biyos keeps one multiplier for both
bounds, positive when the lower one binds, so each one-sided set takes its sign
of it.
"""
bound_dual(::Type{MOI.GreaterThan{Float64}}, multiplier) = max(multiplier, 0.0)

bound_dual(::Type{MOI.LessThan{Float64}}, multiplier) = min(multiplier, 0.0)

bound_dual(::Type{<:Bound}, multiplier) = multiplier

function MOI.get(opt::Optimizer, attr::MOI.DualObjectiveValue)
    MOI.check_result_index_bounds(opt, attr)
    if has_integers(opt)
        why = "a model with a binary or integer variable has no dual objective"
        throw(MOI.UnsupportedAttribute(attr, why))
    elseif !isempty(opt.pairings)
        why = "a model with a complement has no dual objective"
        throw(MOI.UnsupportedAttribute(attr, why))
    end
    return MOI.Utilities.get_fallback(opt, attr, Float64)
end

function MOI.get(opt::Optimizer, attr::MOI.BarrierIterations)
    if MOI.get(opt, MOI.NodeCount()) > 0
        why = "a tree search does not count its iterations"
        throw(MOI.UnsupportedAttribute(attr, why))
    end
    tests = tests_of(opt)
    found = findfirst(==("iterations"), test_name.(Ref(opt), tests))
    if found === nothing
        return Int64(0)
    end
    return Int64(test_value(opt, tests[found]))
end

MOI.get(opt::Optimizer, ::MOI.SolveTimeSec) = opt.relay.elapsed
