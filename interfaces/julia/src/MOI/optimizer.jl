const Bound = Union{
    MOI.GreaterThan{Float64},
    MOI.LessThan{Float64},
    MOI.EqualTo{Float64},
    MOI.Interval{Float64},
}

const Affine = MOI.ScalarAffineFunction{Float64}
const Quadratic = MOI.ScalarQuadraticFunction{Float64}
const Scalar = Union{Affine,Quadratic}

"""
    Optimizer()

A MathOptInterface optimizer that solves with biyos, as in
`JuMP.Model(Biyos.Optimizer)`. It owns a biyos environment, the model it builds
in place and the result of its last solve.
"""
mutable struct Optimizer <: MOI.AbstractOptimizer
    relay::Relay
    mdl::Ptr{LibBiyos.BIYOS_model}
    res::Ptr{LibBiyos.BIYOS_result}
    sense::Union{Nothing,MOI.OptimizationSense}
    objective::Union{Nothing,Type{<:Scalar}}
    lower::Vector{Union{Nothing,Type{<:Bound}}}
    upper::Vector{Union{Nothing,Type{<:Bound}}}
    rows::Vector{Tuple{Type,Type}}

    function Optimizer()
        env = Ref{Ptr{LibBiyos.BIYOS_env}}(C_NULL)
        if LibBiyos.BIYOS_newenv(env) != LibBiyos.BIYOS_OK
            error("biyos could not create an environment")
        end
        opt = new(Relay(env[]), C_NULL, C_NULL)
        finalizer(free, opt)
        MOI.empty!(opt)
        return opt
    end
end

function free(opt::Optimizer)
    opt.relay.silent = true
    free_result(opt)
    LibBiyos.BIYOS_freemdl(opt.mdl)
    opt.mdl = C_NULL
    LibBiyos.BIYOS_freeenv(opt.relay.env)
    opt.relay.env = C_NULL
    return nothing
end

function free_result(opt::Optimizer)
    LibBiyos.BIYOS_freeres(opt.res)
    opt.res = C_NULL
    return nothing
end

function MOI.empty!(opt::Optimizer)
    free_result(opt)
    if opt.mdl != C_NULL
        checked(opt, LibBiyos.BIYOS_freemdl, opt.mdl)
        opt.mdl = C_NULL
    end
    mdl = Ref{Ptr{LibBiyos.BIYOS_model}}(C_NULL)
    checked(opt, LibBiyos.BIYOS_newmdl, opt.relay.env, mdl)
    opt.mdl = mdl[]
    fun = Ref{LibBiyos.BIYOS_index}()
    checked(opt, LibBiyos.BIYOS_addfun, opt.mdl, 1, fun)
    none = C_NULL
    checked(opt, LibBiyos.BIYOS_addobj, opt.mdl, 1, fun, none, none, none, none)
    opt.sense = nothing
    opt.objective = nothing
    opt.lower = []
    opt.upper = []
    opt.rows = []
    return nothing
end

function MOI.is_empty(opt::Optimizer)
    return isempty(opt.lower) &&
           isempty(opt.rows) &&
           opt.sense === nothing &&
           opt.objective === nothing &&
           isempty(MOI.get(opt, MOI.Name()))
end

function MOI.get(opt::Optimizer, ::MOI.ListOfModelAttributesSet)
    held = MOI.AbstractModelAttribute[]
    if opt.sense !== nothing
        push!(held, MOI.ObjectiveSense())
    end
    if opt.objective !== nothing
        push!(held, MOI.ObjectiveFunction{opt.objective}())
    end
    if !isempty(MOI.get(opt, MOI.Name()))
        push!(held, MOI.Name())
    end
    return held
end

MOI.supports_incremental_interface(::Optimizer) = true

function MOI.copy_to(dest::Optimizer, src::MOI.ModelLike)
    return MOI.Utilities.default_copy_to(dest, src)
end

"""
    checked(opt, f, arguments...)

Call the biyos entry point `f` on `arguments` under [`guard`](@ref), and throw
the message of the environment's last error unless it returns `BIYOS_OK`.
"""
function checked(opt::Optimizer, f, arguments...)
    status = guard(() -> f(arguments...), opt.relay)
    if status != LibBiyos.BIYOS_OK
        throw(ErrorException("biyos: " * last_error(opt.relay.env)))
    end
    return nothing
end

function last_error(env::Ptr{LibBiyos.BIYOS_env})
    size = sizeof(LibBiyos.BIYOS_error)
    err = Ref(LibBiyos.BIYOS_error(size, LibBiyos.BIYOS_OK, C_NULL, C_NULL))
    LibBiyos.BIYOS_lasterror(env, err)
    return unsafe_string(err[].msg)
end

column(x::MOI.VariableIndex) = LibBiyos.BIYOS_index(x.value - 1)

column(c::MOI.ConstraintIndex{MOI.VariableIndex}) =
    LibBiyos.BIYOS_index(c.value - 1)

row(c::MOI.ConstraintIndex) = LibBiyos.BIYOS_index(c.value - 1)
