const BOOL = LibBiyos.BIYOS_OPTKND_BOOL
const INT = LibBiyos.BIYOS_OPTKND_INT
const DBL = LibBiyos.BIYOS_OPTKND_DBL
const STR = LibBiyos.BIYOS_OPTKND_STR
const ENUM = LibBiyos.BIYOS_OPTKND_ENUM
const FLG = LibBiyos.BIYOS_OPTKND_FLG

const READERS = Dict(
    BOOL => (LibBiyos.BIYOS_getenvboolopt, LibBiyos.BIYOS_int),
    INT => (LibBiyos.BIYOS_getenvintopt, LibBiyos.BIYOS_int),
    DBL => (LibBiyos.BIYOS_getenvdblopt, Float64),
    STR => (LibBiyos.BIYOS_getenvstropt, Cstring),
    ENUM => (LibBiyos.BIYOS_getenvintopt, LibBiyos.BIYOS_int),
)

const WRITERS = Dict(
    BOOL => LibBiyos.BIYOS_setenvboolopt,
    INT => LibBiyos.BIYOS_setenvintopt,
    DBL => LibBiyos.BIYOS_setenvdblopt,
    STR => LibBiyos.BIYOS_setenvstropt,
    ENUM => LibBiyos.BIYOS_setenvintopt,
)

const MAXTIME = MOI.RawOptimizerAttribute("maxtime")

"""
    Option(id, kind)

A biyos option of the optimizer's environment: its id and its
`BIYOS_OPTKND_` kind. `RawOptimizerAttribute` values take the kind's Julia
form: `Bool`, an integer, a number, a string, the name of an enum value, or a
pair `(on, off)` of masks for flags.
"""
struct Option
    id::LibBiyos.BIYOS_int
    kind::LibBiyos.BIYOS_int
end

MOI.get(::Optimizer, ::MOI.SolverName) = "biyos"

MOI.get(::Optimizer, ::MOI.SolverVersion) = string(library_version())

MOI.supports(::Optimizer, ::MOI.Silent) = true

MOI.get(opt::Optimizer, ::MOI.Silent) = opt.relay.silent

function MOI.set(opt::Optimizer, ::MOI.Silent, silent::Bool)
    opt.relay.silent = silent
    return nothing
end

MOI.supports(::Optimizer, ::MOI.TimeLimitSec) = true

function MOI.get(opt::Optimizer, ::MOI.TimeLimitSec)
    seconds = MOI.get(opt, MAXTIME)
    return isinf(seconds) ? nothing : seconds
end

function MOI.set(opt::Optimizer, ::MOI.TimeLimitSec, seconds::Real)
    MOI.set(opt, MAXTIME, Float64(seconds))
    return nothing
end

function MOI.set(opt::Optimizer, ::MOI.TimeLimitSec, ::Nothing)
    option = option_of(opt, MAXTIME)
    default = Ref{Float64}()
    reader = LibBiyos.BIYOS_getoptdbldflt
    checked(opt, reader, opt.relay.env, option.id, default)
    MOI.set(opt, MAXTIME, default[])
    return nothing
end

function MOI.supports(opt::Optimizer, attr::MOI.RawOptimizerAttribute)
    return attr.name in option_names(opt)
end

function MOI.get(opt::Optimizer, attr::MOI.RawOptimizerAttribute)
    return read_option(opt, option_of(opt, attr))
end

function MOI.set(opt::Optimizer, attr::MOI.RawOptimizerAttribute, value)
    write_option(opt, option_of(opt, attr), value)
    return nothing
end

function option_names(opt::Optimizer)
    env = opt.relay.env
    n = Ref{LibBiyos.BIYOS_int}()
    checked(opt, LibBiyos.BIYOS_getnopt, env, n)
    return [option_name(opt, id) for id = 1:n[]]
end

function option_name(opt::Optimizer, id)
    name = Ref{Cstring}()
    checked(opt, LibBiyos.BIYOS_getoptname, opt.relay.env, id, name)
    return unsafe_string(name[])
end

function option_of(opt::Optimizer, attr::MOI.RawOptimizerAttribute)
    if !MOI.supports(opt, attr)
        throw(MOI.UnsupportedAttribute(attr))
    end
    env = opt.relay.env
    id = Ref{LibBiyos.BIYOS_int}()
    checked(opt, LibBiyos.BIYOS_getoptid, env, attr.name, id)
    kind = Ref{LibBiyos.BIYOS_int}()
    checked(opt, LibBiyos.BIYOS_getoptknd, env, id[], kind)
    return Option(id[], kind[])
end

function read_option(opt::Optimizer, option::Option)
    env = opt.relay.env
    if option.kind == FLG
        on = Ref{LibBiyos.BIYOS_mask}()
        off = Ref{LibBiyos.BIYOS_mask}()
        checked(opt, LibBiyos.BIYOS_getenvflgopt, env, option.id, on, off)
        return (on[], off[])
    end
    reader, slot = READERS[option.kind]
    val = Ref{slot}()
    checked(opt, reader, env, option.id, val)
    return option_value(opt, option, val[])
end

function option_value(opt::Optimizer, option::Option, val)
    if option.kind == BOOL
        return !iszero(val)
    elseif option.kind == STR
        return unsafe_string(val)
    elseif option.kind == ENUM
        return enum_name(opt, option, val)
    end
    return val
end

function write_option(opt::Optimizer, option::Option, value)
    env = opt.relay.env
    if option.kind == FLG
        on, off = value
        checked(opt, LibBiyos.BIYOS_setenvflgopt, env, option.id, on, off)
        return nothing
    end
    val = argument_of(opt, option, value)
    checked(opt, WRITERS[option.kind], env, option.id, val)
    return nothing
end

argument_of(::Optimizer, ::Option, value) = value

argument_of(::Optimizer, ::Option, value::Bool) = LibBiyos.BIYOS_int(value)

function argument_of(opt::Optimizer, option::Option, value::AbstractString)
    if option.kind == ENUM
        return enum_number(opt, option, value)
    end
    return value
end

function enum_values(opt::Optimizer, option::Option)
    env = opt.relay.env
    n = Ref{LibBiyos.BIYOS_index}()
    checked(opt, LibBiyos.BIYOS_getnoptval, env, option.id, n)
    vals = Vector{LibBiyos.BIYOS_int}(undef, n[])
    names = Vector{Cstring}(undef, n[])
    reader = LibBiyos.BIYOS_getoptval
    checked(opt, reader, env, option.id, n[], vals, names)
    return vals, unsafe_string.(names)
end

function enum_name(opt::Optimizer, option::Option, val)
    vals, names = enum_values(opt, option)
    return names[findfirst(==(val), vals)]
end

function enum_number(opt::Optimizer, option::Option, name)
    vals, names = enum_values(opt, option)
    found = findfirst(==(name), names)
    if found === nothing
        throw(ArgumentError("option $(option.id): no value named \"$name\""))
    end
    return vals[found]
end
