const TERMINATIONS = Dict(
    LibBiyos.BIYOS_TRM_NONE => MOI.OTHER_ERROR,
    LibBiyos.BIYOS_TRM_OPTIMAL => MOI.OPTIMAL,
    LibBiyos.BIYOS_TRM_LOCAL => MOI.LOCALLY_SOLVED,
    LibBiyos.BIYOS_TRM_NEARLOCAL => MOI.ALMOST_LOCALLY_SOLVED,
    LibBiyos.BIYOS_TRM_ITERLIM => MOI.ITERATION_LIMIT,
    LibBiyos.BIYOS_TRM_TIMELIM => MOI.TIME_LIMIT,
    LibBiyos.BIYOS_TRM_CPULIM => MOI.TIME_LIMIT,
    LibBiyos.BIYOS_TRM_EVALLIM => MOI.OTHER_LIMIT,
    LibBiyos.BIYOS_TRM_STOP => MOI.INTERRUPTED,
    LibBiyos.BIYOS_TRM_NODELIM => MOI.NODE_LIMIT,
    LibBiyos.BIYOS_TRM_INFEAS => MOI.LOCALLY_INFEASIBLE,
    LibBiyos.BIYOS_TRM_LOCINFEAS => MOI.LOCALLY_INFEASIBLE,
    LibBiyos.BIYOS_TRM_UNBND => MOI.DUAL_INFEASIBLE,
    LibBiyos.BIYOS_TRM_SLOW => MOI.SLOW_PROGRESS,
    LibBiyos.BIYOS_TRM_NUMERIC => MOI.NUMERICAL_ERROR,
)

const PROVED = Dict(
    MOI.LOCALLY_SOLVED => MOI.OPTIMAL,
    MOI.ALMOST_LOCALLY_SOLVED => MOI.ALMOST_OPTIMAL,
    MOI.LOCALLY_INFEASIBLE => MOI.INFEASIBLE,
)

const POINTS = Dict(
    LibBiyos.BIYOS_RES_NONE => MOI.NO_SOLUTION,
    LibBiyos.BIYOS_RES_FEAS => MOI.FEASIBLE_POINT,
    LibBiyos.BIYOS_RES_NEARFEAS => MOI.NEARLY_FEASIBLE_POINT,
    LibBiyos.BIYOS_RES_INFEAS => MOI.INFEASIBLE_POINT,
    LibBiyos.BIYOS_RES_CER => MOI.INFEASIBILITY_CERTIFICATE,
    LibBiyos.BIYOS_RES_NEARCER => MOI.NEARLY_INFEASIBILITY_CERTIFICATE,
    LibBiyos.BIYOS_RES_UNKNOWN => MOI.UNKNOWN_RESULT_STATUS,
)

const CLAIMS = Dict(
    LibBiyos.BIYOS_CLM_NONE => :none,
    LibBiyos.BIYOS_CLM_LOCAL => :local,
    LibBiyos.BIYOS_CLM_GLOBAL => :global,
)

"""
    Claim()

What the last solve proved: `:global`, `:local` or `:none`. The termination
status says `OPTIMAL` only on `:global`; this attribute tells a local solution
from one nothing proves.
"""
struct Claim <: MOI.AbstractModelAttribute end

MOI.is_set_by_optimize(::Claim) = true

const FITS = Dict(
    LibBiyos.BIYOS_FIT_NONE => :none,
    LibBiyos.BIYOS_FIT_EXACT => :exact,
    LibBiyos.BIYOS_FIT_TOL => :tolerance,
)

"""
    Fit()

Whether the integers of the last answer fit the model as given, without its
tolerances: `:exact` when the point returned meets it, `:tolerance` when no
point with these integers does, and `:none` when this is not known, or when
the model has no integer variable or no answer.
"""
struct Fit <: MOI.AbstractModelAttribute end

MOI.is_set_by_optimize(::Fit) = true

function MOI.optimize!(opt::Optimizer)
    free_result(opt)
    copy_bounds(opt)
    res = Ref{Ptr{LibBiyos.BIYOS_result}}(C_NULL)
    try
        checked(opt, LibBiyos.BIYOS_solve, opt.mdl, res)
    finally
        opt.res = res[]
    end
    return nothing
end

function MOI.get(opt::Optimizer, ::MOI.TerminationStatus)
    if opt.res == C_NULL
        return MOI.OPTIMIZE_NOT_CALLED
    end
    trm = LibBiyos.BIYOS_getrestrm(opt.res)
    return termination_of(trm, LibBiyos.BIYOS_getresclm(opt.res))
end

function termination_of(trm, clm)
    found = TERMINATIONS[trm]
    if clm == LibBiyos.BIYOS_CLM_GLOBAL
        return get(PROVED, found, found)
    end
    return found
end

function MOI.get(opt::Optimizer, ::Claim)
    if opt.res == C_NULL
        return :none
    end
    return CLAIMS[LibBiyos.BIYOS_getresclm(opt.res)]
end

function MOI.get(opt::Optimizer, ::Fit)
    if opt.res == C_NULL
        return :none
    end
    return FITS[LibBiyos.BIYOS_getresfit(opt.res)]
end

function MOI.get(opt::Optimizer, attr::MOI.PrimalStatus)
    return point_status(opt, attr, LibBiyos.BIYOS_getresprim)
end

function MOI.get(opt::Optimizer, attr::MOI.DualStatus)
    return point_status(opt, attr, LibBiyos.BIYOS_getresdual)
end

function point_status(opt::Optimizer, attr, reader)
    if opt.res == C_NULL || attr.result_index != 1
        return MOI.NO_SOLUTION
    end
    return POINTS[reader(opt.res)]
end

function MOI.get(opt::Optimizer, ::MOI.ResultCount)
    if MOI.get(opt, MOI.PrimalStatus()) == MOI.NO_SOLUTION &&
       MOI.get(opt, MOI.DualStatus()) == MOI.NO_SOLUTION
        return 0
    end
    return 1
end

function MOI.get(opt::Optimizer, ::MOI.RawStatusString)
    held = filter(
        test -> test_verdict(opt, test) == LibBiyos.BIYOS_VRD_PASS,
        tests_of(opt),
    )
    return join(test_name.(Ref(opt), held), ", ")
end

function tests_of(opt::Optimizer)
    return 0:(LibBiyos.BIYOS_getnrestest(opt.res)-1)
end

function test_verdict(opt::Optimizer, test)
    vrd = Ref{LibBiyos.BIYOS_int}()
    none = C_NULL
    reader = LibBiyos.BIYOS_getrestest
    checked(opt, reader, opt.res, test, none, vrd, none, none, none, none, none)
    return vrd[]
end

function test_value(opt::Optimizer, test)
    val = Ref{Float64}()
    none = C_NULL
    reader = LibBiyos.BIYOS_getrestest
    checked(opt, reader, opt.res, test, none, none, val, none, none, none, none)
    return val[]
end

function test_name(opt::Optimizer, test)
    len = Ref{Csize_t}()
    reader = LibBiyos.BIYOS_getrestestname
    checked(opt, reader, opt.res, test, 0, C_NULL, len)
    buf = Vector{UInt8}(undef, len[] + 1)
    checked(opt, reader, opt.res, test, length(buf), buf, len)
    return String(resize!(buf, len[]))
end
