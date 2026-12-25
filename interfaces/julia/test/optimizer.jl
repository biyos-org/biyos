import MathOptInterface as MOI

function constants(prefix)
    held =
        filter(n -> startswith(string(n), prefix), names(LibBiyos; all = true))
    return Set(getfield(LibBiyos, name) for name in held)
end

function silent_optimizer(opt = Biyos.Optimizer())
    MOI.set(opt, MOI.Silent(), true)
    return opt
end

function bridged_optimizer()
    make = Biyos.Optimizer
    return silent_optimizer(MOI.instantiate(make; with_bridge_type = Float64))
end

function cached_optimizer()
    cache = MOI.Utilities.Model{Float64}()
    return MOI.Utilities.CachingOptimizer(cache, silent_optimizer())
end

function projection(opt)
    x = MOI.add_variables(opt, 2)
    row = MOI.add_constraint(opt, 1.0x[1] + 1.0x[2], MOI.LessThan(1.0))
    f = 1.0x[1] * x[1] + 1.0x[2] * x[2] - 2.0x[1] - 2.0x[2]
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    MOI.set(opt, MOI.ObjectiveFunction{typeof(f)}(), f)
    return x, row
end

option(name) = MOI.RawOptimizerAttribute(name)

function kept(opt, name, value)
    MOI.set(opt, option(name), value)
    return MOI.get(opt, option(name)) == value
end

@testset "status tables" begin
    @test keys(Biyos.TERMINATIONS) == constants("BIYOS_TRM_")
    @test keys(Biyos.POINTS) == constants("BIYOS_RES_")
    @test keys(Biyos.CLAIMS) == constants("BIYOS_CLM_")
end

@testset "event kinds" begin
    @test Set(Biyos.KINDS) == constants("BIYOS_EVTKND_")
end

@testset "termination" begin
    solved = LibBiyos.BIYOS_TRM_LOCAL
    infeasible = LibBiyos.BIYOS_TRM_INFEAS
    unproved = LibBiyos.BIYOS_CLM_LOCAL
    proved = LibBiyos.BIYOS_CLM_GLOBAL
    unclaimed = LibBiyos.BIYOS_CLM_NONE
    @test Biyos.termination_of(solved, unproved) == MOI.LOCALLY_SOLVED
    @test Biyos.termination_of(solved, proved) == MOI.OPTIMAL
    @test Biyos.termination_of(infeasible, proved) == MOI.INFEASIBLE
    @test Biyos.termination_of(infeasible, unproved) == MOI.LOCALLY_INFEASIBLE
    @test Biyos.termination_of(infeasible, unclaimed) == MOI.LOCALLY_INFEASIBLE
    limit = LibBiyos.BIYOS_TRM_ITERLIM
    @test Biyos.termination_of(limit, unclaimed) == MOI.ITERATION_LIMIT
    unnamed = LibBiyos.BIYOS_TRM_NONE
    @test Biyos.termination_of(unnamed, unclaimed) == MOI.OTHER_ERROR
    opt = silent_optimizer()
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.OPTIMIZE_NOT_CALLED
end

@testset "claim" begin
    opt = silent_optimizer()
    @test MOI.get(opt, Biyos.Claim()) == :none
    @test MOI.get(opt, MOI.BarrierIterations()) == 0
    x, row = projection(opt)
    MOI.optimize!(opt)
    @test MOI.get(opt, Biyos.Claim()) == :local
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.LOCALLY_SOLVED
    @test MOI.get.(opt, MOI.VariablePrimal(), x) ≈ [0.5, 0.5] atol = 1e-6
    @test MOI.get(opt, MOI.ConstraintDual(), row) ≈ -1.0 atol = 1e-6
    @test occursin("stationarity", MOI.get(opt, MOI.RawStatusString()))
    @test MOI.get(opt, MOI.BarrierIterations()) > 0
    @test MOI.get(opt, MOI.SolveTimeSec()) > 0
    MOI.empty!(opt)
    @test MOI.get(opt, Biyos.Claim()) == :none
end

@testset "objective bound" begin
    opt = silent_optimizer()
    @test_throws MOI.GetAttributeNotAllowed MOI.get(opt, MOI.ObjectiveBound())
    @test MOI.get(opt, MOI.NodeCount()) === Int64(0)
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.Interval(1.0, 2.0))
    f = 1.0x + 3.0
    MOI.set(opt, MOI.ObjectiveFunction{typeof(f)}(), f)
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.ObjectiveBound()) ≈ 4 atol = 1e-6
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MAX_SENSE)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.ObjectiveBound()) ≈ 5 atol = 1e-6
    @test MOI.get(opt, MOI.NodeCount()) === Int64(0)
end

@testset "no objective bound" begin
    opt = silent_optimizer()
    projection(opt)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.ObjectiveBound()) == -Inf
end

@testset "options" begin
    opt = silent_optimizer()
    @test kept(opt, "maxiter", 7)
    @test kept(opt, "feastol_abs", 1e-7)
    @test kept(opt, "stopping", "kkt")
    @test !MOI.supports(opt, option("absent"))
    @test_throws MOI.UnsupportedAttribute MOI.set(opt, option("absent"), 1)
    @test_throws ArgumentError MOI.set(opt, option("stopping"), "absent")
    @test_throws ErrorException MOI.set(opt, option("maxiter"), -1)
    projection(opt)
    MOI.set(opt, option("maxiter"), 1)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.ITERATION_LIMIT
    @test MOI.get(opt, Biyos.Claim()) == :none
end

@testset "option kinds" begin
    opt = silent_optimizer()
    @test kept(opt, "presolve", false)
    @test kept(opt, "repro", "model.repro")
    MOI.set(opt, MOI.TimeLimitSec(), 30)
    @test MOI.get(opt, MOI.TimeLimitSec()) == 30
    MOI.set(opt, MOI.TimeLimitSec(), nothing)
    @test MOI.get(opt, MOI.TimeLimitSec()) === nothing
end

@testset "second bound" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.Interval(0.0, 1.0))
    lower = MOI.GreaterThan(0.5)
    upper = MOI.LessThan(0.5)
    @test_throws MOI.LowerBoundAlreadySet MOI.add_constraint(opt, x, lower)
    @test_throws MOI.UpperBoundAlreadySet MOI.add_constraint(opt, x, upper)
end

@testset "cleared name" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.set(opt, MOI.VariableName(), x, "x")
    held = MOI.ListOfVariableAttributesSet()
    @test MOI.get(opt, held) == [MOI.VariableName()]
    MOI.set(opt, MOI.VariableName(), x, "")
    @test MOI.get(opt, MOI.VariableName(), x) == ""
    @test MOI.get(opt, MOI.VariableIndex, "x") === nothing
    @test isempty(MOI.get(opt, held))
end

@testset "name lookup" begin
    opt = Biyos.Optimizer()
    x, _ = projection(opt)
    for T in (MOI.VariableIndex, MOI.ConstraintIndex)
        @test (@test_logs MOI.get(opt, T, "absent")) === nothing
    end
    MOI.set.(opt, MOI.VariableName(), x, "twin")
    twins() = MOI.get(opt, MOI.VariableIndex, "twin")
    refusal = @test_logs thrown(twins)
    @test refusal isa ErrorException
    @test occursin("twin", refusal.msg)
    @test !MOI.get(opt, MOI.Silent())
end

@testset "result kept" begin
    opt = Biyos.Optimizer()
    projection(opt)
    solve() = MOI.optimize!(opt)
    @test thrown(() -> with_logger(solve, Thrower())) isa Failure
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.LOCALLY_SOLVED
    if Sys.isunix()
        stopper = Interrupter(:iter, true)
        @test thrown(() -> with_logger(solve, stopper)) isa InterruptException
        @test MOI.get(opt, MOI.TerminationStatus()) == MOI.INTERRUPTED
        @test MOI.get(opt, Biyos.Claim()) == :none
    end
end

@testset "release" begin
    opt = silent_optimizer()
    projection(opt)
    MOI.optimize!(opt)
    finalize(opt)
    @test opt.res == opt.mdl == opt.relay.env == C_NULL
end
