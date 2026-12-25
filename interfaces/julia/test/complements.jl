const QUARTET = [0.4, -0.7, 1.3, 0.2]

const vectorize = MOI.Utilities.vectorize

expressions(entries...) = MOI.VectorNonlinearFunction(Any[entries...])

const FORMS = (
    variables = x -> vectorize([x[2], x[1], x[3], x[4]]),
    affine = x -> vectorize([
        2.0x[1] - 1.0x[4] + 3.0,
        1.0x[2] - 1.0,
        1.0x[3],
        0.5x[4] + 0.5x[4],
    ]),
    quadratic = x -> vectorize([
        1.0x[1] * x[1] - 1.0x[2],
        2.0x[1] * x[3] + 1.0,
        1.0x[3] + 0.0x[1] * x[1],
        1.0x[4] + 0.0x[1] * x[1],
    ]),
    nonlinear = x ->
        expressions(nl(:exp, x[1]), nl(:*, x[1], x[2]), 1.0x[3], x[4]),
)

complements(n) = MOI.Complements(n)

records_held(opt) = count_of(opt, LibBiyos.BIYOS_getnccon)

function records_of(opt)
    n = records_held(opt)
    fun1 = Vector{LibBiyos.BIYOS_index}(undef, n)
    fun2 = Vector{LibBiyos.BIYOS_index}(undef, n)
    lb = Vector{Float64}(undef, n)
    ub = Vector{Float64}(undef, n)
    reader = LibBiyos.BIYOS_getcconrg
    @test reader(opt.mdl, 0, n, fun1, fun2, lb, ub) == OK
    return (; fun1, fun2, lb, ub)
end

function complement_of(form)
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 4)
    MOI.add_constraint(opt, x[3], MOI.Interval(0.0, 10.0))
    MOI.add_constraint(opt, x[4], MOI.LessThan(2.0))
    f = FORMS[form](x)
    return opt, x, f, MOI.add_constraint(opt, f, complements(4))
end

@testset "complement of $form" for form in keys(FORMS)
    opt, x, f, c = complement_of(form)
    F, S = typeof(f), MOI.Complements
    @test MOI.is_valid(opt, c)
    @test !MOI.is_valid(opt, typeof(c)(c.value + 1))
    for G in setdiff([typeof(other(x)) for other in FORMS], [F])
        @test !MOI.is_valid(opt, MOI.ConstraintIndex{G,S}(c.value))
    end
    @test MOI.get(opt, MOI.NumberOfConstraints{F,S}()) == 1
    @test MOI.get(opt, MOI.ListOfConstraintIndices{F,S}()) == [c]
    @test (F, S) in MOI.get(opt, MOI.ListOfConstraintTypesPresent())
    @test MOI.get(opt, MOI.ConstraintSet(), c) == complements(4)
    read = MOI.get(opt, MOI.ConstraintFunction(), c)
    @test read isa F
    @test value_of(read, x, QUARTET) ≈ value_of(f, x, QUARTET)
    records = records_of(opt)
    values = values_at(opt, QUARTET)
    @test values[records.fun2 .+ 1] ≈ value_of(f, x, QUARTET)[1:2]
    @test values[records.fun1 .+ 1] ≈ QUARTET[3:4]
    @test records.lb == [0.0, -Inf]
    @test records.ub == [10.0, 2.0]
end

@testset "deleted complement of $form" for form in keys(FORMS)
    opt, x, f, c = complement_of(form)
    kept = MOI.add_constraint(opt, f, complements(4))
    held = functions_of(opt)
    MOI.delete(opt, c)
    invalid = MOI.InvalidIndex(c)
    @test !MOI.is_valid(opt, c)
    @test_throws invalid MOI.delete(opt, c)
    @test_throws invalid MOI.get(opt, MOI.ConstraintFunction(), c)
    @test_throws invalid MOI.get(opt, MOI.ConstraintSet(), c)
    @test records_held(opt) == 2
    @test functions_of(opt) == held - 4
    F = typeof(f)
    @test MOI.get(opt, MOI.ListOfConstraintIndices{F,MOI.Complements}()) ==
          [kept]
    read = MOI.get(opt, MOI.ConstraintFunction(), kept)
    @test value_of(read, x, QUARTET) ≈ value_of(f, x, QUARTET)
end

const STRANGER = MOI.VariableIndex(9)

const OPERATOR = MOI.UnsupportedNonlinearOperator

const REFUSED = (
    ("twice a variable", ArgumentError, x -> [1.0x[1], 2.0x[2]]),
    ("a shifted variable", ArgumentError, x -> [1.0x[1], 1.0x[2] + 1.0]),
    ("two variables", ArgumentError, x -> [1.0x[1], 1.0x[1] + 1.0x[2]]),
    ("a constant", ArgumentError, x -> [1.0x[1], 0.0x[2] + 1.0]),
    ("a square", ArgumentError, x -> [1.0x[1] * x[2], 1.0x[2] * x[2]]),
    ("a product added", ArgumentError, x -> [1.0x[1] * y + 1.0y for y in x]),
    ("an expression", ArgumentError, x -> [nl(:exp, x[1]), nl(:exp, x[2])]),
    ("a doubling", ArgumentError, x -> [nl(:exp, x[1]), nl(:*, 2.0, x[2])]),
    ("a difference", ArgumentError, x -> [nl(:exp, x[1]), nl(:-, 1.0, x[2])]),
    ("a sum", ArgumentError, x -> [nl(:exp, x[1]), nl(:+, x...)]),
    ("a product", ArgumentError, x -> [nl(:exp, x[1]), nl(:*, 1.0, x...)]),
    ("a product of two", ArgumentError, x -> [nl(:exp, x[1]), nl(:*, x...)]),
    ("an infinite weight", ArgumentError, x -> [Inf * x[1], 1.0x[2]]),
    ("an operator", OPERATOR, x -> [nl(:f, x[1]), nl(:+, x[2])]),
    ("two operands", ErrorException, x -> [nl(:exp, x...), nl(:+, x[2])]),
    ("a stranger", MOI.InvalidIndex, x -> [1.0x[1], 1.0STRANGER]),
    ("a stranger alone", MOI.InvalidIndex, x -> [x[1], STRANGER]),
    ("a stranger first", MOI.InvalidIndex, x -> [STRANGER, x[1]]),
)

@testset "refused $name" for (name, refusal, entries) in REFUSED
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    held = functions_of(opt)
    f = vectorize(entries(x))
    @test_throws refusal MOI.add_constraint(opt, f, complements(2))
    @test functions_of(opt) == held
    @test records_held(opt) == 0
    @test isempty(MOI.get(opt, MOI.ListOfConstraintTypesPresent()))
end

@testset "refused dimension" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    f = MOI.VectorOfVariables(x)
    @test_throws DimensionMismatch MOI.add_constraint(opt, f, complements(4))
    empty = MOI.VectorOfVariables(MOI.VariableIndex[])
    @test_throws ArgumentError MOI.add_constraint(opt, empty, complements(0))
    @test records_held(opt) == 0
end

@testset "order of complements" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 8)
    F, S = MOI.VectorOfVariables, MOI.Complements
    added = [MOI.add_constraint(opt, F([y, y]), complements(2)) for y in x]
    listed = MOI.ListOfConstraintIndices{F,S}()
    @test MOI.get(opt, listed) == added
end

@testset "emptied model" begin
    opt, x, f, c = complement_of(:variables)
    MOI.empty!(opt)
    @test !MOI.is_valid(opt, c)
    @test isempty(MOI.get(opt, MOI.ListOfConstraintTypesPresent()))
end

function solved_point(opt, x)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.LOCALLY_SOLVED
    return MOI.get.(opt, MOI.VariablePrimal(), x)
end

@testset "nonlinear complement solved" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 4)
    MOI.add_constraint.(opt, x, MOI.Interval(0.0, 10.0))
    MOI.set.(opt, MOI.VariablePrimalStart(), x, 1.0)
    f = expressions(
        nl(:+, nl(:*, -1.0, x[3], x[3]), nl(:*, -1.0, x[4]), 2.0),
        nl(:+, nl(:^, x[3], 3), nl(:*, -2.0, x[4], x[4]), 2.0),
        nl(:+, nl(:^, x[1], 5), -1.0x[2] + 2.0x[3] - 2.0x[4] - 2.0),
        nl(
            :+,
            nl(:*, 2.0, x[2], x[2], x[2]),
            1.0x[1] - 2.0x[3] + 4.0x[4] - 6.0,
        ),
        x...,
    )
    MOI.add_constraint(opt, f, complements(8))
    best = [1.2847523, 0.9729165, 0.9093762, 1.1730350]
    @test solved_point(opt, x) ≈ best rtol = 1e-6
end

@testset "quadratic complement solved" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    MOI.add_constraint.(opt, x, MOI.Interval(0.0, 10.0))
    MOI.set.(opt, MOI.VariablePrimalStart(), x, 1.0)
    f = vectorize([
        1.0x[1] * x[1] + 1.0x[2] - 3.0,
        1.0x[1] * x[2] + 1.0,
        1.0x[1] + 0.0x[1] * x[1],
        1.0x[2] + 0.0x[1] * x[1],
    ])
    c = MOI.add_constraint(opt, f, complements(4))
    @test solved_point(opt, x) ≈ [sqrt(3.0), 0.0] atol = 1e-6
    @test MOI.get(opt, MOI.ConstraintPrimal(), c) ≈ [0.0, 1.0, sqrt(3.0), 0.0] atol =
        1e-6
end

@testset "one variable paired twice" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.GreaterThan(0.0))
    f = vectorize([1.0x - 1.0, 2.0x - 2.0, 1.0x, 1.0x])
    MOI.add_constraint(opt, f, complements(4))
    @test solved_point(opt, [x]) ≈ [1.0] atol = 1e-6
end

@testset "bounds changed after the complement" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    centre = [3.0, 4.0]
    lower = MOI.add_constraint.(opt, x, MOI.GreaterThan(0.0))
    f = vectorize([1.0x[1] - 3.0, 1.0x[1]])
    MOI.add_constraint(opt, f, complements(2))
    g = vectorize([1.0x[2] - 4.0, 1.0x[2]])
    MOI.add_constraint(opt, g, complements(2))
    @test solved_point(opt, x) ≈ centre atol = 1e-6
    upper = MOI.add_constraint.(opt, x, MOI.LessThan(2.0))
    @test solved_point(opt, x) ≈ [2.0, 2.0] atol = 1e-6
    MOI.set(opt, MOI.ConstraintSet(), upper[2], MOI.LessThan(1.0))
    @test solved_point(opt, x) ≈ [2.0, 1.0] atol = 1e-6
    MOI.delete(opt, upper[1])
    @test solved_point(opt, x) ≈ [3.0, 1.0] atol = 1e-6
    MOI.delete(opt, upper[2])
    MOI.set(opt, MOI.ConstraintSet(), lower[1], MOI.GreaterThan(5.0))
    @test solved_point(opt, x) ≈ [5.0, 4.0] atol = 1e-6
end

@testset "integer beside a complement" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    MOI.add_constraint(opt, x[2], MOI.Integer())
    f = vectorize([1.0x[1] - 1.0, 1.0x[1]])
    MOI.add_constraint(opt, f, complements(2))
    @test_throws "variable 1: the interior point" MOI.optimize!(opt)
end

const PINNED = (variables = [1, 2, 3, 4], affine = [3, 4])

@testset "pinned variable of $form" for form in keys(PINNED)
    opt, x, f, c = complement_of(form)
    for i in PINNED[form]
        refusal = @test_throws MOI.DeleteNotAllowed MOI.delete(opt, x[i])
        @test refusal.value.index == x[i]
    end
    refusal = @test_throws MOI.DeleteNotAllowed MOI.delete(opt, x[2:3])
    @test refusal.value.index in x[2:3]
    @test all(MOI.is_valid.(opt, x))
    read = MOI.get(opt, MOI.ConstraintFunction(), c)
    @test value_of(read, x, QUARTET) ≈ value_of(f, x, QUARTET)
    MOI.delete(opt, c)
    MOI.delete(opt, x)
    @test MOI.get(opt, MOI.NumberOfVariables()) == 0
end

@testset "free variable of a complement" begin
    opt, x, f, c = complement_of(:affine)
    MOI.delete(opt, x[1])
    @test !MOI.is_valid(opt, x[1])
    read = MOI.get(opt, MOI.ConstraintFunction(), c)
    left = MOI.Utilities.remove_variable(f, x[1])
    @test value_of(read, x, QUARTET) ≈ value_of(left, x, QUARTET)
end

@testset "named complement" begin
    opt, x, f, c = complement_of(:affine)
    second = MOI.add_constraint(opt, f, complements(4))
    row = MOI.add_constraint(opt, 1.0x[1], MOI.LessThan(1.0))
    name = MOI.ConstraintName()
    F, S = typeof(f), MOI.Complements
    listed = MOI.ListOfConstraintAttributesSet{F,S}()
    @test MOI.supports(opt, name, typeof(c))
    @test MOI.get(opt, name, c) == ""
    @test isempty(MOI.get(opt, listed))
    MOI.set.(opt, name, [c, second, row], ["balance", "market", "supply"])
    @test MOI.get(opt, listed) == [name]
    @test MOI.get.(opt, name, [c, second, row]) ==
          ["balance", "market", "supply"]
    @test MOI.get(opt, MOI.ConstraintIndex, "market") == second
    @test MOI.get(opt, typeof(c), "market") == second
    @test MOI.get(opt, typeof(row), "market") === nothing
    @test MOI.get(opt, typeof(c), "supply") === nothing
    @test MOI.get(opt, MOI.ConstraintIndex, "supply") == row
    @test MOI.get(opt, MOI.ConstraintIndex, "none") === nothing
    MOI.delete(opt, c)
    @test MOI.get(opt, name, second) == "market"
    @test MOI.get(opt, MOI.ConstraintIndex, "market") == second
    @test MOI.get(opt, MOI.ConstraintIndex, "balance") === nothing
    MOI.set(opt, name, second, "")
    @test MOI.get(opt, name, second) == ""
end

@testset "name held twice" begin
    opt, x, f, c = complement_of(:affine)
    second = MOI.add_constraint(opt, f, complements(4))
    row = MOI.add_constraint(opt, 1.0x[1], MOI.LessThan(1.0))
    name = MOI.ConstraintName()
    kinds = (MOI.ConstraintIndex, typeof(c), typeof(row))
    for other in (second, row)
        MOI.set.(opt, name, [c, other], "supply")
        for kind in kinds
            @test_throws ErrorException MOI.get(opt, kind, "supply")
        end
        MOI.set(opt, name, other, "")
        @test MOI.get(opt, MOI.ConstraintIndex, "supply") == c
    end
end

@testset "no multiplier" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.GreaterThan(0.0))
    f = vectorize([1.0x - 1.0, 1.0x])
    c = MOI.add_constraint(opt, f, complements(2))
    @test solved_point(opt, [x]) ≈ [1.0] atol = 1e-6
    dual = MOI.UnsupportedAttribute{MOI.ConstraintDual}
    @test_throws dual MOI.get(opt, MOI.ConstraintDual(), c)
    objective = MOI.UnsupportedAttribute{MOI.DualObjectiveValue}
    @test_throws objective MOI.get(opt, MOI.DualObjectiveValue())
    MOI.delete(opt, c)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.DualObjectiveValue()) == 0.0
end

@testset "supported form $F" for F in (
    MOI.VectorOfVariables,
    MOI.VectorAffineFunction{Float64},
    MOI.VectorQuadraticFunction{Float64},
    MOI.VectorNonlinearFunction,
)
    opt = Biyos.Optimizer()
    @test MOI.supports_constraint(opt, F, MOI.Complements)
    @test !MOI.supports_constraint(opt, F, MOI.Nonnegatives)
end

@testset "complement through a cache" begin
    opt = cached_optimizer()
    x = MOI.add_variables(opt, 2)
    f = vectorize([1.0x[1] - 3.0, 1.0x[1]])
    c = MOI.add_constraint(opt, f, complements(2))
    d = MOI.add_constraint(opt, vectorize(x), complements(2))
    MOI.add_constraint.(opt, x, MOI.Interval(0.0, 2.0))
    MOI.set(opt, MOI.ConstraintName(), c, "balance")
    @test solved_point(opt, x) ≈ [2.0, 0.0] atol = 1e-6
    @test MOI.get(opt, MOI.ConstraintPrimal(), c) ≈ [-1.0, 2.0] atol = 1e-6
    dual = MOI.UnsupportedAttribute{MOI.ConstraintDual}
    @test_throws dual MOI.get(opt, MOI.ConstraintDual(), c)
    @test_throws dual MOI.get(opt, MOI.ConstraintDual(), d)
    objective = MOI.UnsupportedAttribute{MOI.DualObjectiveValue}
    @test_throws objective MOI.get(opt, MOI.DualObjectiveValue())
end
