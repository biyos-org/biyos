using Biyos
using Biyos: LibBiyos
using Base.CoreLogging: AbstractLogger, Debug, Error, with_logger
using Test

const OK = LibBiyos.BIYOS_OK
const SEED = LibBiyos.BIYOS_OPT_SEED
const SIGINT = 2

struct Failure <: Exception end

struct Thrower <: AbstractLogger end

mutable struct Interrupter <: AbstractLogger
    key::Symbol
    waits::Bool
    sent::Bool
end

Interrupter(key, waits) = Interrupter(key, waits, false)

const Uncaught = Union{Thrower,Interrupter}

Base.CoreLogging.min_enabled_level(::Uncaught) = Debug
Base.CoreLogging.shouldlog(::Uncaught, arguments...) = true
Base.CoreLogging.catch_exceptions(::Uncaught) = false

function Base.CoreLogging.handle_message(::Thrower, arguments...; fields...)
    throw(Failure())
end

function Base.CoreLogging.handle_message(
    logger::Interrupter,
    arguments...;
    fields...,
)
    if !logger.sent && haskey(fields, logger.key)
        logger.sent = true
        ccall(:kill, Cint, (Cint, Cint), getpid(), SIGINT)
        Libc.systemsleep(0.05)
        if logger.waits
            GC.safepoint()
        end
    end
    return nothing
end

function thrown(f)
    try
        f()
    catch error
        return error
    end
    return nothing
end

function message_of(f, arguments...)
    try
        f(arguments...)
    catch error
        return sprint(showerror, error)
    end
    return ""
end

function quadratic(env)
    mdl = Ref{Ptr{LibBiyos.BIYOS_model}}(C_NULL)
    @test LibBiyos.BIYOS_newmdl(env, mdl) == OK
    none = C_NULL
    funs = LibBiyos.BIYOS_index[0, 0]
    vars = LibBiyos.BIYOS_index[0, 1]
    @test LibBiyos.BIYOS_addvar(mdl[], 2, none, zeros(2), none, none) == OK
    @test LibBiyos.BIYOS_addfun(mdl[], 1, none) == OK
    @test LibBiyos.BIYOS_addlinterm(mdl[], 2, funs, vars, [-1.0, -2.0]) == OK
    @test LibBiyos.BIYOS_addquadterm(mdl[], 2, funs, vars, vars, ones(2)) == OK
    @test LibBiyos.BIYOS_addobj(mdl[], 1, funs, none, none, none, none) == OK
    return mdl[]
end

logged(f, relay, logger) =
    thrown(() -> with_logger(() -> Biyos.guard(f, relay), logger))

function environment()
    env = Ref{Ptr{LibBiyos.BIYOS_env}}(C_NULL)
    @test LibBiyos.BIYOS_newenv(env) == OK
    return env[]
end

function solved(logger)
    env = environment()
    relay = Biyos.Relay(env)
    mdl = quadratic(env)
    res = Ref{Ptr{LibBiyos.BIYOS_result}}(C_NULL)
    status = Ref{Union{Nothing,Cint}}(nothing)
    solve() = status[] = LibBiyos.BIYOS_solve(mdl, res)
    raised = logged(solve, relay, logger)
    if status[] === nothing
        return (; trm = nothing, raised)
    end
    @test status[] == OK
    trm = LibBiyos.BIYOS_getrestrm(res[])
    LibBiyos.BIYOS_freeres(res[])
    Biyos.guard(() -> LibBiyos.BIYOS_freemdl(mdl), relay)
    Biyos.guard(() -> LibBiyos.BIYOS_freeenv(env), relay)
    return (; trm, raised)
end

bad_option(env) = LibBiyos.BIYOS_setenvintopt(env, -1, 0)

function refused(logger)
    env = environment()
    relay = Biyos.Relay(env)
    status = Ref{Union{Nothing,Cint}}(nothing)
    fail() = status[] = bad_option(env)
    raised = logged(fail, relay, logger)
    Biyos.guard(() -> LibBiyos.BIYOS_freeenv(env), relay)
    return (; status = status[], raised)
end

@testset "Biyos" begin
    @testset "path" begin
        @test Biyos.library_path("given", "variable") == "given"
        @test Biyos.library_path(nothing, "variable") == "variable"
        message = message_of(Biyos.library_path, nothing, nothing)
        @test occursin("Biyos.set_library", message)
        @test occursin("BIYOS_LIBRARY", message)
    end

    @testset "version" begin
        @test Biyos.check_version(v"1.2.3", v"1.2.0") === nothing
        @test_throws ErrorException Biyos.check_version(v"1.3.0", v"1.2.0")
        @test_throws ErrorException Biyos.check_version(v"2.2.0", v"1.2.0")
        message = message_of(Biyos.check_version, v"1.3.0", v"1.2.0")
        @test occursin("1.3.0", message)
        @test occursin("1.2.0", message)
    end

    @testset "load" begin
        @test Biyos.library_version() == pkgversion(Biyos)
    end

    @testset "environment" begin
        env = Ref{Ptr{LibBiyos.BIYOS_env}}(C_NULL)
        @test LibBiyos.BIYOS_newenv(env) == OK
        @test env[] != C_NULL
        name = Ref{Cstring}()
        @test LibBiyos.BIYOS_getoptname(env[], SEED, name) == OK
        option = Ref{LibBiyos.BIYOS_int}()
        @test LibBiyos.BIYOS_getoptid(env[], unsafe_string(name[]), option) ==
              OK
        @test option[] == SEED
        @test LibBiyos.BIYOS_freeenv(env[]) == OK
    end

    @testset "events" begin
        logger = TestLogger(; min_level = Debug)
        @test solved(logger).raised === nothing
        spans = filter(r -> haskey(r.kwargs, :edge), logger.logs)
        @test !isempty(spans)
        @test all(r -> r.level == Debug, spans)
        iterations = filter(r -> haskey(r.kwargs, :iter), logger.logs)
        @test !isempty(iterations)
        @test all(r -> r.level == Debug, iterations)
        @test all(r -> r._module == Biyos, iterations)
        @test all(r -> r.kwargs[:iter] isa String, iterations)
        @test all(
            r -> tryparse(Float64, r.kwargs[:time]) !== nothing,
            iterations,
        )
        @test !occursin("iter=", first(iterations).message)
    end

    @testset "default logger" begin
        logger = TestLogger()
        @test solved(logger).raised === nothing
        @test !any(r -> haskey(r.kwargs, :edge), logger.logs)
        @test !any(r -> haskey(r.kwargs, :iter), logger.logs)
    end

    @testset "error event" begin
        logger = TestLogger(; min_level = Debug)
        outcome = refused(logger)
        @test outcome.status != OK
        @test outcome.raised === nothing
        @test any(r -> r.level == Error, logger.logs)
    end

    @testset "logger exception" begin
        @test solved(Thrower()).raised isa Failure
        @test refused(Thrower()).raised isa Failure
    end

    @testset "foreign data" begin
        env = environment()
        hook = Biyos.trampoline()
        data = Ref(0)
        idx = Ref{LibBiyos.BIYOS_index}()
        kind = LibBiyos.BIYOS_EVTKND_MSG
        lowest = LibBiyos.BIYOS_EVTLVL_DBG
        GC.@preserve data begin
            address = pointer_from_objref(data)
            added =
                LibBiyos.BIYOS_addenvhook(env, hook, address, kind, lowest, idx)
            @test added == OK
            @test bad_option(env) != OK
        end
        @test LibBiyos.BIYOS_freeenv(env) == OK
    end

    if Sys.isunix()
        @testset "interrupt" begin
            Base.exit_on_sigint(false)
            outcome = solved(Interrupter(:iter, false))
            @test outcome.trm == LibBiyos.BIYOS_TRM_STOP
            @test outcome.raised isa InterruptException
            refusal = refused(Interrupter(:code, true))
            @test refusal.raised isa InterruptException
        end
    end

    include("optimizer.jl")
    include("fit.jl")
    include("modification.jl")
    include("nonlinear.jl")
    include("integers.jl")
    include("complements.jl")
    include("suite.jl")
end
