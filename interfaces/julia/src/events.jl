using Base.CoreLogging: Debug, Error, Info, Warn, @logmsg

const KINDS = (
    LibBiyos.BIYOS_EVTKND_MSG,
    LibBiyos.BIYOS_EVTKND_INV,
    LibBiyos.BIYOS_EVTKND_SPAN,
    LibBiyos.BIYOS_EVTKND_ITER,
    LibBiyos.BIYOS_EVTKND_NODE,
    LibBiyos.BIYOS_EVTKND_SOL,
)

const LEVELS = Dict(
    LibBiyos.BIYOS_EVTLVL_DBG => Debug,
    LibBiyos.BIYOS_EVTLVL_INFO => Info,
    LibBiyos.BIYOS_EVTLVL_WARN => Warn,
    LibBiyos.BIYOS_EVTLVL_ERR => Error,
)

const TRACES = (
    LibBiyos.BIYOS_EVTKND_SPAN,
    LibBiyos.BIYOS_EVTKND_ITER,
    LibBiyos.BIYOS_EVTKND_NODE,
)

"""
    Relay(env)

Send the events of the biyos environment `env` to Julia logging, with the text
as the message, the time and fields as key-value pairs and the module as the
group. An event keeps its level, except that iterations, nodes and spans go to
`Debug`, which Julia's default logger hides. The library holds the relay's
address, so its owner roots it until `env` is freed, and makes the calls on
`env` and its models through [`guard`](@ref). A silent relay logs nothing.
Either way it keeps the wall time of the last `solve` span, in seconds.
"""
mutable struct Relay
    env::Ptr{LibBiyos.BIYOS_env}
    depth::Int
    raised::Any
    silent::Bool
    begun::Int64
    elapsed::Float64

    function Relay(env::Ptr{LibBiyos.BIYOS_env})
        relay = new(env, 0, nothing, false, 0, NaN)
        hook = trampoline()
        for kind in KINDS
            add_hook(relay, hook, kind)
        end
        return relay
    end
end

"""
    quietly(f, relay)

Call `f()` while `relay` is silent, for a refusal the caller answers itself.
"""
function quietly(f, relay::Relay)
    silent = relay.silent
    relay.silent = true
    try
        return f()
    finally
        relay.silent = silent
    end
end

function add_hook(relay::Relay, hook::Ptr{Cvoid}, kind)
    data = pointer_from_objref(relay)
    lowest = LibBiyos.BIYOS_EVTLVL_DBG
    idx = Ref{LibBiyos.BIYOS_index}()
    status = LibBiyos.BIYOS_addenvhook(relay.env, hook, data, kind, lowest, idx)
    if status != LibBiyos.BIYOS_OK
        error("biyos refused the hook on events of kind $kind: status $status")
    end
    return nothing
end

function deliver(evt::Ptr{LibBiyos.BIYOS_event}, data::Ptr{Cvoid})
    relay = nothing
    try
        relay = unsafe_pointer_to_objref(data)::Relay
        interruptible(() -> receive(relay, evt), relay)
    catch caught
        if relay isa Relay
            keep(relay, caught)
        end
    end
    return nothing
end

function receive(relay::Relay, evt::Ptr{LibBiyos.BIYOS_event})
    if is_solve(evt)
        time_solve(relay, evt)
    end
    if !relay.silent
        log_event(evt)
    end
    return nothing
end

function is_solve(evt::Ptr{LibBiyos.BIYOS_event})
    return LibBiyos.BIYOS_getevtknd(evt) == LibBiyos.BIYOS_EVTKND_SPAN &&
           group_of(evt) == :solver &&
           text_of(evt) == "solve"
end

function time_solve(relay::Relay, evt::Ptr{LibBiyos.BIYOS_event})
    span = Dict(fields_of(evt))
    wall = parse(Int64, span[:wall])
    if span[:edge] == "begin"
        relay.begun = wall
        relay.elapsed = NaN
    else
        relay.elapsed = (wall - relay.begun) / 1e9
    end
    return nothing
end

trampoline() =
    @cfunction(deliver, Cvoid, (Ptr{LibBiyos.BIYOS_event}, Ptr{Cvoid}))

function log_event(evt::Ptr{LibBiyos.BIYOS_event})
    level = level_of(evt)
    @logmsg(
        level,
        text_of(evt),
        _group = group_of(evt),
        _file = nothing,
        _line = nothing,
        fields_of(evt)...,
    )
    return nothing
end

function level_of(evt::Ptr{LibBiyos.BIYOS_event})
    if LibBiyos.BIYOS_getevtknd(evt) in TRACES
        return Debug
    end
    return LEVELS[LibBiyos.BIYOS_getevtlvl(evt)]
end

text_of(evt::Ptr{LibBiyos.BIYOS_event}) =
    unsafe_string(LibBiyos.BIYOS_getevttext(evt))

group_of(evt::Ptr{LibBiyos.BIYOS_event}) =
    Symbol(unsafe_string(LibBiyos.BIYOS_getevtmod(evt)))

function fields_of(evt::Ptr{LibBiyos.BIYOS_event})
    count = LibBiyos.BIYOS_getnevtfld(evt)
    return [:time => time_of(evt); [field(evt, fld) for fld = 0:(count-1)]]
end

function time_of(evt::Ptr{LibBiyos.BIYOS_event})
    return String(first(split(line_of(evt), ' '; limit = 2)))
end

function line_of(evt::Ptr{LibBiyos.BIYOS_event})
    len = Ref{Csize_t}()
    LibBiyos.BIYOS_fmttext(evt, 0, C_NULL, len)
    buf = Vector{UInt8}(undef, len[] + 1)
    LibBiyos.BIYOS_fmttext(evt, length(buf), buf, len)
    return String(resize!(buf, len[]))
end

function field(evt::Ptr{LibBiyos.BIYOS_event}, fld)
    name = unsafe_string(LibBiyos.BIYOS_getevtfldname(evt, fld))
    value = unsafe_string(LibBiyos.BIYOS_getevtfldval(evt, fld))
    return Symbol(name) => value
end
