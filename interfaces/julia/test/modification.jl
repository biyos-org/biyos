import MathOptInterface as MOI

const HELD = 3.0
const ASKED = 0.1

coefficient_of(terms, x) = only(t.coefficient for t in terms if t.variable == x)

function square_of(f::MOI.ScalarQuadraticFunction, x)
    return only(t.coefficient for t in f.quadratic_terms if t.variable_1 == x)
end

function solution_of(opt, x, rows)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.LOCALLY_SOLVED
    primal = MOI.get.(opt, MOI.VariablePrimal(), x)
    dual = MOI.get.(opt, MOI.ConstraintDual(), rows)
    return MOI.get(opt, MOI.ObjectiveValue()), primal, dual
end

function changed_model(opt)
    x = MOI.add_variables(opt, 3)
    MOI.add_constraint.(opt, x, MOI.GreaterThan(0.0))
    upper = MOI.add_constraint(opt, x[1], MOI.LessThan(4.0))
    total = MOI.add_constraint(opt, 1.0x[1] + 1.0x[2], MOI.LessThan(1.0))
    spare = MOI.add_constraint(opt, 1.0x[2] + 1.0x[3], MOI.GreaterThan(2.0))
    last = MOI.add_constraint(opt, 1.0x[1] - 1.0x[3], MOI.LessThan(5.0))
    f = 1.0x[1] * x[1] + 1.0x[2] * x[2] + 1.0x[3] * x[3] - 2.0x[1]
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    MOI.set(opt, MOI.ObjectiveFunction{typeof(f)}(), f)
    MOI.optimize!(opt)
    MOI.delete(opt, spare)
    MOI.delete(opt, x[2])
    MOI.set(opt, MOI.ConstraintSet(), upper, MOI.LessThan(0.75))
    MOI.set(opt, MOI.ConstraintSet(), total, MOI.LessThan(0.5))
    change = MOI.ScalarCoefficientChange(x[3], 2.0)
    MOI.modify(opt, total, change)
    objective = MOI.ObjectiveFunction{typeof(f)}()
    MOI.modify(opt, objective, MOI.ScalarConstantChange(1.0))
    MOI.modify(opt, objective, MOI.ScalarCoefficientChange(x[3], -1.0))
    square = MOI.ScalarQuadraticCoefficientChange(x[3], x[3], 4.0)
    MOI.modify(opt, objective, square)
    return [x[1], x[3]], [total, last]
end

function fresh_model(opt)
    x = MOI.add_variables(opt, 2)
    MOI.add_constraint.(opt, x, MOI.GreaterThan(0.0))
    MOI.add_constraint(opt, x[1], MOI.LessThan(0.75))
    total = MOI.add_constraint(opt, 1.0x[1] + 2.0x[2], MOI.LessThan(0.5))
    last = MOI.add_constraint(opt, 1.0x[1] - 1.0x[2], MOI.LessThan(5.0))
    f = 1.0x[1] * x[1] + 2.0x[2] * x[2] - 2.0x[1] - 1.0x[2] + 1.0
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    MOI.set(opt, MOI.ObjectiveFunction{typeof(f)}(), f)
    return x, [total, last]
end

@testset "changed and fresh" begin
    changed = silent_optimizer()
    obj, x, y = solution_of(changed, changed_model(changed)...)
    fresh = silent_optimizer()
    fresh_obj, fresh_x, fresh_y = solution_of(fresh, fresh_model(fresh)...)
    @test obj ≈ fresh_obj atol = 1e-7
    @test x ≈ fresh_x atol = 1e-7
    @test y ≈ fresh_y atol = 1e-7
end

@testset "coefficient set" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    c = MOI.add_constraint(opt, HELD * x[1], MOI.LessThan(1.0))
    MOI.modify(opt, c, MOI.ScalarCoefficientChange(x[1], ASKED))
    MOI.modify(opt, c, MOI.ScalarCoefficientChange(x[2], ASKED))
    f = MOI.get(opt, MOI.ConstraintFunction(), c)
    @test coefficient_of(f.terms, x[1]) === ASKED
    @test coefficient_of(f.terms, x[2]) === ASKED
    g = HELD * x[1] * x[1] + HELD * x[1]
    objective = MOI.ObjectiveFunction{typeof(g)}()
    MOI.set(opt, objective, g)
    MOI.modify(opt, objective, MOI.ScalarCoefficientChange(x[1], ASKED))
    square = MOI.ScalarQuadraticCoefficientChange(x[1], x[1], ASKED)
    MOI.modify(opt, objective, square)
    held = MOI.get(opt, objective)
    @test coefficient_of(held.affine_terms, x[1]) === ASKED
    @test square_of(held, x[1]) === ASKED
end

@testset "refused change" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    f = 1.0x[1] * x[1] + 2.0x[1] + 3.0x[2]
    c = MOI.add_constraint(opt, f, MOI.LessThan(1.0))
    objective = MOI.ObjectiveFunction{typeof(f)}()
    MOI.set(opt, objective, f)
    for bad in (NaN, Inf)
        linear = MOI.ScalarCoefficientChange(x[1], bad)
        square = MOI.ScalarQuadraticCoefficientChange(x[1], x[1], bad)
        g = 1.0x[1] * x[1] + bad * x[2]
        for change in (linear, square)
            @test_throws ArgumentError MOI.modify(opt, c, change)
            @test_throws ArgumentError MOI.modify(opt, objective, change)
        end
        @test_throws ArgumentError MOI.set(opt, MOI.ConstraintFunction(), c, g)
        @test_throws ArgumentError MOI.set(opt, objective, g)
    end
    @test MOI.get(opt, MOI.ConstraintFunction(), c) ≈ f
    @test MOI.get(opt, objective) ≈ f
end

@testset "deleted variable" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 3)
    MOI.set.(opt, MOI.VariableName(), x, ["a", "b", "c"])
    bound = MOI.add_constraint(opt, x[3], MOI.Interval(1.0, 2.0))
    c = MOI.add_constraint(opt, 1.0x[1] + 2.0x[2] + 3.0x[3], MOI.LessThan(1.0))
    MOI.optimize!(opt)
    MOI.delete(opt, x[2])
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.OPTIMIZE_NOT_CALLED
    @test !MOI.is_valid(opt, x[2])
    @test MOI.get(opt, MOI.ListOfVariableIndices()) == [x[1], x[3]]
    @test MOI.get(opt, MOI.VariableIndex, "c") == x[3]
    @test MOI.get(opt, MOI.VariableName(), x[3]) == "c"
    @test MOI.get(opt, MOI.ConstraintSet(), bound) == MOI.Interval(1.0, 2.0)
    f = MOI.get(opt, MOI.ConstraintFunction(), c)
    @test coefficient_of(f.terms, x[3]) == 3.0
    @test_throws MOI.InvalidIndex MOI.delete(opt, x[2])
    MOI.delete(opt, bound)
    @test !MOI.is_valid(opt, bound)
    S = MOI.Interval{Float64}
    @test MOI.get(opt, MOI.NumberOfConstraints{MOI.VariableIndex,S}()) == 0
end

@testset "empty delete" begin
    opt = silent_optimizer()
    _, row = projection(opt)
    MOI.optimize!(opt)
    objective = MOI.get(opt, MOI.ObjectiveValue())
    MOI.delete(opt, MOI.VariableIndex[])
    MOI.delete(opt, typeof(row)[])
    @test MOI.get(opt, MOI.ObjectiveValue()) == objective
end

@testset "deleted row" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    rows = [MOI.add_constraint(opt, 1.0x, MOI.LessThan(k)) for k = 1.0:3.0]
    MOI.set.(opt, MOI.ConstraintName(), rows, ["r1", "r2", "r3"])
    MOI.delete(opt, rows[1:2])
    @test !MOI.is_valid(opt, rows[1])
    @test MOI.get(opt, MOI.ConstraintIndex, "r3") == rows[3]
    @test MOI.get(opt, MOI.ConstraintSet(), rows[3]) == MOI.LessThan(3.0)
    F = MOI.ScalarAffineFunction{Float64}
    S = MOI.LessThan{Float64}
    @test MOI.get(opt, MOI.ListOfConstraintIndices{F,S}()) == [rows[3]]
end

@testset "starts" begin
    opt = silent_optimizer()
    x, row = projection(opt)
    start = MOI.VariablePrimalStart()
    dual = MOI.ConstraintDualStart()
    @test MOI.get(opt, start, x[2]) === nothing
    MOI.set(opt, start, x[2], 0.25)
    MOI.set(opt, dual, row, -0.5)
    @test MOI.get(opt, start, x[2]) == 0.25
    @test MOI.get(opt, dual, row) == -0.5
    @test start in MOI.get(opt, MOI.ListOfVariableAttributesSet())
    F = MOI.ScalarAffineFunction{Float64}
    S = MOI.LessThan{Float64}
    held = MOI.ListOfConstraintAttributesSet{F,S}()
    @test dual in MOI.get(opt, held)
    MOI.delete(opt, x[1])
    @test MOI.get(opt, start, x[2]) == 0.25
    MOI.set(opt, start, x[2], nothing)
    MOI.set(opt, dual, row, nothing)
    @test MOI.get(opt, start, x[2]) === nothing
    @test MOI.get(opt, dual, row) === nothing
end
