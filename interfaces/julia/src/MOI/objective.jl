const SENSES = Dict(
    MOI.MIN_SENSE => LibBiyos.BIYOS_OBJSENSE_MIN,
    MOI.MAX_SENSE => LibBiyos.BIYOS_OBJSENSE_MAX,
    MOI.FEASIBILITY_SENSE => LibBiyos.BIYOS_OBJSENSE_MIN,
)

const OBJECTIVE = LibBiyos.BIYOS_index(0)

MOI.supports(::Optimizer, ::MOI.ObjectiveSense) = true

MOI.supports(::Optimizer, ::MOI.ObjectiveFunction{<:Scalar}) = true

function MOI.get(opt::Optimizer, ::MOI.ObjectiveSense)
    return something(opt.sense, MOI.FEASIBILITY_SENSE)
end

function MOI.set(
    opt::Optimizer,
    ::MOI.ObjectiveSense,
    sense::MOI.OptimizationSense,
)
    if sense == MOI.FEASIBILITY_SENSE
        clear_objective(opt)
        opt.objective = nothing
    end
    biyos = Ref(LibBiyos.BIYOS_int(SENSES[sense]))
    setter = LibBiyos.BIYOS_setobjsensesp
    checked(opt, setter, opt.mdl, 1, Ref(OBJECTIVE), biyos)
    opt.sense = sense
    return nothing
end

function MOI.get(opt::Optimizer, ::MOI.ObjectiveFunctionType)
    return something(opt.objective, Affine)
end

function MOI.set(
    opt::Optimizer,
    ::MOI.ObjectiveFunction{F},
    f::F,
) where {F<:Scalar}
    check_variables(opt, f)
    clear_objective(opt)
    load(opt, objective_function(opt), f)
    opt.objective = F
    return nothing
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ObjectiveFunction{F},
) where {F<:MOI.AbstractScalarFunction}
    form = MOI.get(opt, MOI.ObjectiveFunctionType())
    return convert(F, function_of(opt, objective_function(opt), form))
end

function MOI.modify(
    opt::Optimizer,
    ::MOI.ObjectiveFunction{<:Scalar},
    change::MOI.ScalarCoefficientChange,
)
    set_linear(opt, objective_function(opt), change)
    opt.objective = something(opt.objective, Affine)
    return nothing
end

function MOI.modify(
    opt::Optimizer,
    ::MOI.ObjectiveFunction{<:Scalar},
    change::MOI.ScalarConstantChange,
)
    fun = Ref(objective_function(opt))
    cst = Ref(Float64(change.new_constant))
    checked(opt, LibBiyos.BIYOS_setcstsp, opt.mdl, 1, fun, cst)
    opt.objective = something(opt.objective, Affine)
    return nothing
end

function MOI.modify(
    opt::Optimizer,
    ::MOI.ObjectiveFunction{<:Scalar},
    change::MOI.ScalarQuadraticCoefficientChange,
)
    if opt.objective !== Quadratic
        throw(MOI.ModifyObjectiveNotAllowed(change))
    end
    set_quadratic(opt, objective_function(opt), change)
    return nothing
end

function clear_objective(opt::Optimizer)
    fun = Ref(objective_function(opt))
    checked(opt, LibBiyos.BIYOS_clrfunsp, opt.mdl, 1, fun)
    return nothing
end

function objective_function(opt::Optimizer)
    fun = Ref{LibBiyos.BIYOS_index}()
    none = C_NULL
    getter = LibBiyos.BIYOS_getobjsp
    checked(opt, getter, opt.mdl, 1, Ref(OBJECTIVE), fun, none, none, none)
    return fun[]
end
