const Bound = Union{
    MOI.GreaterThan{Float64},
    MOI.LessThan{Float64},
    MOI.EqualTo{Float64},
    MOI.Interval{Float64},
}

const Kind = Union{MOI.Integer,MOI.ZeroOne}
const Domain = Union{Bound,Kind}

const Affine = MOI.ScalarAffineFunction{Float64}
const Quadratic = MOI.ScalarQuadraticFunction{Float64}
const Scalar = Union{Affine,Quadratic}
const Nonlinear = MOI.ScalarNonlinearFunction
const Form = Union{Scalar,Nonlinear}
const VectorForm = Union{
    MOI.VectorOfVariables,
    MOI.VectorAffineFunction{Float64},
    MOI.VectorQuadraticFunction{Float64},
    MOI.VectorNonlinearFunction,
}

"""
    Numbering()

The biyos position of each MOI index of one family. MOI indices never change
and biyos renumbers on deletion: `positions[i]` is the position of index `i`,
-1 once deleted, and `indices[p + 1]` the index at position `p`.
"""
struct Numbering
    positions::Vector{Int}
    indices::Vector{Int}
end

Numbering() = Numbering(Int[], Int[])

function add!(numbering::Numbering, n)
    first = length(numbering.positions) + 1
    added = first:(first+n-1)
    held = length(numbering.indices)
    append!(numbering.positions, held:(held+n-1))
    append!(numbering.indices, added)
    return added
end

function holds(numbering::Numbering, i)
    return 1 <= i <= length(numbering.positions) && numbering.positions[i] >= 0
end

index_at(numbering::Numbering, position) = numbering.indices[position+1]

"""
    renumber!(numbering, map)

Apply the `map` of a biyos deletion, whose entry `p + 1` is the new position
of position `p` or -1, in one pass over the indices.
"""
function renumber!(numbering::Numbering, map)
    resize!(numbering.indices, count(>=(0), map))
    for (i, position) in enumerate(numbering.positions)
        if position >= 0
            moved = map[position+1]
            numbering.positions[i] = moved
            if moved >= 0
                numbering.indices[moved+1] = i
            end
        end
    end
    return nothing
end

"""
    Pairing(form, paired, pinned)

A constraint in `MOI.Complements`: the type of its function, the variable of
each of its pairs, and the variables it cannot lose.
"""
struct Pairing
    form::Type{<:VectorForm}
    paired::Vector{MOI.VariableIndex}
    pinned::Vector{MOI.VariableIndex}
end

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
    objective::Union{Nothing,Type{<:Form}}
    lower::Vector{Union{Nothing,Bound}}
    upper::Vector{Union{Nothing,Bound}}
    integer::Vector{Union{Nothing,MOI.Integer}}
    binary::Vector{Union{Nothing,MOI.ZeroOne}}
    rows::Vector{Tuple{Type,Type}}
    pairings::Dict{Int,Pairing}
    variables::Numbering
    constraints::Numbering
    complements::Numbering
    block::Union{Nothing,Block}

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

"""
    renumber!(opt, numbering, map)

Apply the `map` of a deletion to `numbering`. The result goes with it, since it
reads the positions of the model it solved.
"""
function renumber!(opt::Optimizer, numbering::Numbering, map)
    free_result(opt)
    renumber!(numbering, map)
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
    opt.integer = []
    opt.binary = []
    opt.rows = []
    opt.pairings = Dict()
    opt.variables = Numbering()
    opt.constraints = Numbering()
    opt.complements = Numbering()
    opt.block = nothing
    return nothing
end

function MOI.is_empty(opt::Optimizer)
    return isempty(opt.variables.indices) &&
           isempty(opt.constraints.indices) &&
           opt.sense === nothing &&
           opt.objective === nothing &&
           opt.block === nothing &&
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
    if opt.block !== nothing
        push!(held, MOI.NLPBlock())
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
    return check_status(opt, guard(() -> f(arguments...), opt.relay))
end

function check_status(opt::Optimizer, status)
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

function column(opt::Optimizer, x::MOI.VariableIndex)
    return LibBiyos.BIYOS_index(opt.variables.positions[x.value])
end

function column(opt::Optimizer, c::MOI.ConstraintIndex{MOI.VariableIndex})
    return LibBiyos.BIYOS_index(opt.variables.positions[c.value])
end

function row(opt::Optimizer, c::MOI.ConstraintIndex)
    return LibBiyos.BIYOS_index(opt.constraints.positions[c.value])
end

function variable(opt::Optimizer, column::LibBiyos.BIYOS_index)
    return MOI.VariableIndex(index_at(opt.variables, column))
end
