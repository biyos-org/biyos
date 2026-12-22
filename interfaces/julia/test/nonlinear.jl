import MathOptInterface as MOI

const Nonlinear = MOI.ScalarNonlinearFunction

nl(head, args...) = Nonlinear(head, Any[args...])

function rosenbrock(x)
    first = nl(:^, nl(:-, 1.0, x[1]), 2)
    second = nl(:*, 100.0, nl(:^, nl(:-, x[2], nl(:^, x[1], 2)), 2))
    return nl(:+, first, second)
end

function hs071(x)
    sum = nl(:+, x[1], x[2], x[3])
    objective = nl(:+, nl(:*, x[1], x[4], sum), x[3])
    product = nl(:*, x...)
    squares = nl(:+, [nl(:^, xi, 2) for xi in x]...)
    rows = [(product, MOI.GreaterThan(25.0)), (squares, MOI.EqualTo(40.0))]
    return objective, rows
end

const ROSENBROCK = (
    start = [-1.2, 1.0],
    lower = [-Inf, -Inf],
    upper = [Inf, Inf],
    problem = x -> (rosenbrock(x), []),
    solution = [1.0, 1.0],
)

const HS071 = (
    start = [1.0, 5.0, 5.0, 1.0],
    lower = fill(1.0, 4),
    upper = fill(5.0, 4),
    problem = hs071,
    solution = [1.0, 4.742999, 3.821150, 1.379408],
)

function variables_of(opt, case)
    x = MOI.add_variables(opt, length(case.start))
    for (xi, lb, ub) in zip(x, case.lower, case.upper)
        isfinite(lb) && MOI.add_constraint(opt, xi, MOI.GreaterThan(lb))
        isfinite(ub) && MOI.add_constraint(opt, xi, MOI.LessThan(ub))
    end
    MOI.set.(opt, MOI.VariablePrimalStart(), x, case.start)
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    return x
end

function expressions_model(case)
    opt = silent_optimizer()
    x = variables_of(opt, case)
    objective, rows = case.problem(x)
    MOI.set(opt, MOI.ObjectiveFunction{Nonlinear}(), objective)
    for (f, set) in rows
        MOI.add_constraint(opt, f, set)
    end
    return opt, x
end

function solution_of(model)
    opt, x = model
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.LOCALLY_SOLVED
    return MOI.get.(opt, MOI.VariablePrimal(), x)
end

function count_of(opt, reader)
    n = Ref{LibBiyos.BIYOS_index}()
    @test reader(opt.mdl, n) == OK
    return n[]
end

functions_of(opt) = count_of(opt, LibBiyos.BIYOS_getnfun)

function value_of(f, x, point)
    values = Dict(zip(x, point))
    model = MOI.Utilities.Model{Float64}()
    return MOI.Utilities.eval_variables(v -> values[v], model, f)
end

@testset "nonlinear support" begin
    opt = silent_optimizer()
    @test MOI.supports_constraint(opt, Nonlinear, MOI.LessThan{Float64})
    @test MOI.supports_constraint(opt, Nonlinear, MOI.Interval{Float64})
    @test MOI.supports(opt, MOI.ObjectiveFunction{Nonlinear}())
    @test !MOI.supports(opt, MOI.UserDefinedFunction(:f, 1))
    operators = MOI.get(opt, MOI.ListOfSupportedNonlinearOperators())
    @test :exp in operators
    @test :ifelse in operators
    @test !(:f in operators)
end

@testset "refused expression" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    held = MOI.add_constraint(opt, nl(:exp, x), MOI.LessThan(2.0))
    MOI.set(opt, MOI.ObjectiveFunction{Nonlinear}(), nl(:sin, x))
    funs = functions_of(opt)
    unknown = nl(:f, x)
    malformed = nl(:exp, x, x)
    stranger = nl(:exp, MOI.VariableIndex(9))
    infinite = nl(:+, x, Inf)
    @test_throws MOI.UnsupportedNonlinearOperator(:f) MOI.add_constraint(
        opt,
        unknown,
        MOI.LessThan(1.0),
    )
    @test_throws ErrorException MOI.add_constraint(
        opt,
        malformed,
        MOI.LessThan(1.0),
    )
    @test_throws MOI.InvalidIndex MOI.add_constraint(
        opt,
        stranger,
        MOI.LessThan(1.0),
    )
    @test_throws ArgumentError MOI.add_constraint(
        opt,
        infinite,
        MOI.LessThan(1.0),
    )
    for (head, f) in (
        :ifelse => nl(:ifelse, true, x, 1.0),
        :ifelse => nl(:ifelse, x, x, 1.0),
        :&& => nl(:&&, nl(:<=, x, 1.0), x),
        :f => nl(:ifelse, unknown, x, 1.0),
    )
        refusal =
            @test_throws MOI.UnsupportedNonlinearOperator MOI.add_constraint(
                opt,
                f,
                MOI.LessThan(1.0),
            )
        @test refusal.value.head == head
    end
    for f in (unknown, malformed, stranger, infinite)
        @test_throws Exception MOI.set(opt, MOI.ConstraintFunction(), held, f)
        attr = MOI.ObjectiveFunction{Nonlinear}()
        @test_throws Exception MOI.set(opt, attr, f)
    end
    @test functions_of(opt) == funs
    @test MOI.get(
        opt,
        MOI.NumberOfConstraints{Nonlinear,MOI.LessThan{Float64}}(),
    ) == 1
    @test value_of(MOI.get(opt, MOI.ConstraintFunction(), held), [x], [0.3]) ≈
          exp(0.3)
    objective = MOI.get(opt, MOI.ObjectiveFunction{Nonlinear}())
    @test value_of(objective, [x], [0.3]) ≈ sin(0.3)
end

@testset "expression read back" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    f = nl(:+, nl(:exp, x[1]), nl(:*, 2.0, x[2]), nl(:^, x[1], 2), 3.0)
    c = MOI.add_constraint(opt, f, MOI.LessThan(5.0))
    point = [0.4, -0.7]
    read = MOI.get(opt, MOI.ConstraintFunction(), c)
    @test value_of(read, x, point) ≈ value_of(f, x, point)
    g = nl(:/, nl(:log, nl(:+, x[1], 2.0)), nl(:cos, x[2]))
    MOI.set(opt, MOI.ConstraintFunction(), c, g)
    read = MOI.get(opt, MOI.ConstraintFunction(), c)
    @test value_of(read, x, point) ≈ value_of(g, x, point)
    @test MOI.get(opt, MOI.ConstraintSet(), c) == MOI.LessThan(5.0)
    MOI.set(opt, MOI.ObjectiveFunction{Nonlinear}(), g)
    @test MOI.get(opt, MOI.ObjectiveFunctionType()) == Nonlinear
    read = MOI.get(opt, MOI.ObjectiveFunction{Nonlinear}())
    @test value_of(read, x, point) ≈ value_of(g, x, point)
    affine = 1.0x[1] + 2.0
    MOI.set(opt, MOI.ObjectiveFunction{typeof(affine)}(), affine)
    read = MOI.get(opt, MOI.ObjectiveFunction{Nonlinear}())
    @test value_of(read, x, point) ≈ point[1] + 2.0
    c = MOI.add_constraint(opt, nl(:exp, x[1]), MOI.LessThan(1.0))
    read = MOI.get(opt, MOI.ConstraintFunction(), c)
    @test read.head == :exp
    @test read.args == Any[x[1]]
end

@testset "expressions solve $name" for (name, case) in (
    "Rosenbrock" => ROSENBROCK,
    "HS071" => HS071,
)
    @test solution_of(expressions_model(case)) ≈ case.solution atol = 1e-5
end
