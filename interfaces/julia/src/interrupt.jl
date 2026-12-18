"""
    guard(f, relay)

Call `f()`, a call into biyos that may send events to `relay`, and return its
value. Ctrl-C during the call waits for its next event, where it stops the call
through `BIYOS_interrupt`, so a solve ends with `BIYOS_TRM_STOP`. Once the call
returns, the first exception a logger threw or Ctrl-C raised during it is
thrown.
"""
function guard(f, relay::Relay)
    relay.depth += 1
    try
        return disable_sigint(f)
    finally
        relay.depth -= 1
        if relay.depth == 0
            throw_kept(relay)
        end
    end
end

function interruptible(f, relay::Relay)
    if relay.depth > 0
        return reenable_sigint(f)
    end
    return f()
end

function keep(relay::Relay, caught)
    if caught isa InterruptException
        LibBiyos.BIYOS_interrupt(relay.env)
    end
    if relay.raised === nothing
        relay.raised = caught
    end
    return nothing
end

function throw_kept(relay::Relay)
    raised = relay.raised
    relay.raised = nothing
    if raised !== nothing
        throw(raised)
    end
    return nothing
end
