const CONTINUOUS = LibBiyos.BIYOS_VARKND_CONT
const BINARY = LibBiyos.BIYOS_VARKND_BIN
const INTEGER = LibBiyos.BIYOS_VARKND_INT

function kind_of(opt, x)
    knd = Ref{LibBiyos.BIYOS_int}()
    item = Ref(Biyos.column(opt, x))
    @test LibBiyos.BIYOS_getvarkndsp(opt.mdl, 1, item, knd) == OK
    return knd[]
end

function bounds_of(opt, x)
    lb = Ref{Float64}()
    ub = Ref{Float64}()
    item = Ref(Biyos.column(opt, x))
    @test LibBiyos.BIYOS_getvarbndsp(opt.mdl, 1, item, lb, ub) == OK
    return lb[], ub[]
end

held_by(opt, x) = (kind_of(opt, x), bounds_of(opt, x)...)

function hold(opt, x, sets)
    return [MOI.add_constraint(opt, x, set) for set in sets]
end

function minimize(opt, x)
    f = 1.0x
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    MOI.set(opt, MOI.ObjectiveFunction{typeof(f)}(), f)
    MOI.optimize!(opt)
    return MOI.get(opt, MOI.TerminationStatus())
end

const MEETINGS = (
    ((-1.0, 3.0), (BINARY, 0.0, 1.0)),
    ((2.0, 3.0), (INTEGER, 2.0, 1.0)),
    ((-3.0, -2.0), (INTEGER, 0.0, -2.0)),
    ((0.2, 0.5), (BINARY, 0.2, 0.5)),
)

@testset "binary in $given" for (given, met) in MEETINGS
    bounds = MOI.Interval(given...)
    @testset "$(typeof(first(sets))) first" for sets in (
        [bounds, MOI.ZeroOne()],
        [MOI.ZeroOne(), bounds],
    )
        opt = silent_optimizer()
        x = MOI.add_variable(opt)
        held = hold(opt, x, sets)
        @test held_by(opt, x) == met
        @test MOI.get.(opt, MOI.ConstraintSet(), held) == sets
        MOI.delete(opt, held[findfirst(==(MOI.ZeroOne()), sets)])
        @test held_by(opt, x) == (CONTINUOUS, given...)
        @test MOI.get(
            opt,
            MOI.ConstraintSet(),
            held[findfirst(==(bounds), sets)],
        ) == bounds
    end
end

@testset "one side of a binary" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.ZeroOne())
    @test held_by(opt, x) == (BINARY, 0.0, 1.0)
    lower = MOI.add_constraint(opt, x, MOI.GreaterThan(1.0))
    @test held_by(opt, x) == (BINARY, 1.0, 1.0)
    upper = MOI.add_constraint(opt, x, MOI.LessThan(0.0))
    @test held_by(opt, x) == (INTEGER, 1.0, 0.0)
    MOI.delete(opt, lower)
    @test held_by(opt, x) == (BINARY, 0.0, 0.0)
    MOI.delete(opt, upper)
    @test held_by(opt, x) == (BINARY, 0.0, 1.0)
end

@testset "crossed binary" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    binary, bounds = hold(opt, x, [MOI.ZeroOne(), MOI.Interval(2.0, 3.0)])
    minimize(opt, x)
    @test MOI.get(opt, MOI.PrimalStatus()) != MOI.FEASIBLE_POINT
    @test MOI.is_valid(opt, binary)
    MOI.set(opt, MOI.ConstraintSet(), bounds, MOI.Interval(0.0, 1.0))
    @test held_by(opt, x) == (BINARY, 0.0, 1.0)
    @test minimize(opt, x) in (MOI.OPTIMAL, MOI.LOCALLY_SOLVED)
    @test MOI.get(opt, MOI.VariablePrimal(), x) ≈ 0 atol = 1e-6
end

@testset "binary crossed by rounding" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    hold(opt, x, [MOI.ZeroOne(), MOI.GreaterThan(1 + 1e-9)])
    @test !(minimize(opt, x) in (MOI.INFEASIBLE, MOI.LOCALLY_INFEASIBLE))
end

function present(opt, S)
    pair = (MOI.VariableIndex, S)
    listed = pair in MOI.get(opt, MOI.ListOfConstraintTypesPresent())
    n = MOI.get(opt, MOI.NumberOfConstraints{pair...}())
    @test length(MOI.get(opt, MOI.ListOfConstraintIndices{pair...}())) == n
    @test listed == (n > 0)
    return listed
end

@testset "both kinds, $(typeof(first(sets))) deleted first" for (sets, left) in
                                                                (
    ([MOI.ZeroOne(), MOI.Integer()], (INTEGER, -Inf, Inf)),
    ([MOI.Integer(), MOI.ZeroOne()], (BINARY, 0.0, 1.0)),
)
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    held = hold(opt, x, sets)
    @test held_by(opt, x) == (BINARY, 0.0, 1.0)
    @test present(opt, MOI.Integer) && present(opt, MOI.ZeroOne)
    MOI.delete(opt, first(held))
    @test held_by(opt, x) == left
    @test MOI.is_valid.(opt, held) == [false, true]
    @test !present(opt, typeof(first(sets)))
    MOI.delete(opt, last(held))
    @test held_by(opt, x) == (CONTINUOUS, -Inf, Inf)
end

@testset "deleted integer variable" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    held = MOI.add_constraint.(opt, x, MOI.Integer())
    MOI.delete(opt, x[1])
    @test MOI.is_valid.(opt, held) == [false, true]
    kinds = MOI.ListOfConstraintIndices{MOI.VariableIndex,MOI.Integer}()
    @test MOI.get(opt, kinds) == [held[2]]
end

function knapsack(opt, S)
    x = MOI.add_variables(opt, 2)
    MOI.add_constraint.(opt, x, MOI.Interval(0.0, 5.0))
    MOI.add_constraint.(opt, x, S())
    MOI.add_constraint(opt, 6.0x[1] + 4.0x[2], MOI.LessThan(24.0))
    MOI.add_constraint(opt, 1.0x[1] + 2.0x[2], MOI.LessThan(6.0))
    f = 5.0x[1] + 4.0x[2]
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MAX_SENSE)
    MOI.set(opt, MOI.ObjectiveFunction{typeof(f)}(), f)
    MOI.optimize!(opt)
    return nothing
end

@testset "tree search over $S" for (S, best) in
                                   ((MOI.Integer, 20), (MOI.ZeroOne, 9))
    opt = silent_optimizer()
    knapsack(opt, S)
    gap = MOI.get(opt, option("optgap_rel"))
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.OPTIMAL
    @test MOI.get(opt, MOI.ObjectiveValue()) ≈ best atol = 1e-6
    @test MOI.get(opt, MOI.ObjectiveBound()) ≈ best rtol = gap
    @test MOI.get(opt, MOI.NodeCount()) > 0
end

@testset "no dual objective from $make" for make in
                                            (silent_optimizer, cached_optimizer)
    opt = make()
    knapsack(opt, MOI.Integer)
    refused = MOI.UnsupportedAttribute{MOI.DualObjectiveValue}
    @test_throws refused MOI.get(opt, MOI.DualObjectiveValue())
end

@testset "no iteration count from $make" for make in (
    silent_optimizer,
    cached_optimizer,
)
    opt = make()
    knapsack(opt, MOI.Integer)
    refused = MOI.UnsupportedAttribute{MOI.BarrierIterations}
    @test_throws refused MOI.get(opt, MOI.BarrierIterations())
end

function semiinteger(least)
    opt = bridged_optimizer()
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.Semiinteger(2.0, 3.0))
    MOI.add_constraint(opt, 1.0x, MOI.GreaterThan(least))
    return opt, x, minimize(opt, x)
end

@testset "semi-integer above $least" for (least, best) in
                                         ((0.0, 0), (1.0, 2), (2.5, 3))
    opt, x, status = semiinteger(least)
    @test status in (MOI.OPTIMAL, MOI.LOCALLY_SOLVED)
    @test MOI.get(opt, MOI.VariablePrimal(), x) ≈ best atol = 1e-6
end

@testset "semi-integer above its bounds" begin
    status = last(semiinteger(4.0))
    @test status in (MOI.INFEASIBLE, MOI.LOCALLY_INFEASIBLE)
end
