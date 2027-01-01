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

function evaluator_of(x, objective, rows)
    nlp = MOI.Nonlinear.Model()
    if objective !== nothing
        MOI.Nonlinear.set_objective(nlp, objective)
    end
    for (f, set) in rows
        MOI.Nonlinear.add_constraint(nlp, f, set)
    end
    return MOI.Nonlinear.Evaluator(nlp, MOI.Nonlinear.SparseReverseMode(), x)
end

function block_of(x, case)
    objective, rows = case.problem(x)
    return MOI.NLPBlockData(evaluator_of(x, objective, rows))
end

function block_model(case)
    opt = silent_optimizer()
    x = variables_of(opt, case)
    MOI.set(opt, MOI.NLPBlock(), block_of(x, case))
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

rows_held(opt) = count_of(opt, LibBiyos.BIYOS_getncon)

function value_of(f, x, point)
    values = Dict(zip(x, point))
    model = MOI.Utilities.Model{Float64}()
    return MOI.Utilities.eval_variables(v -> values[v], model, f)
end

function values_at(opt, point)
    f = Vector{Float64}(undef, functions_of(opt))
    @test LibBiyos.BIYOS_evalf(opt.mdl, point, f) == OK
    return f
end

function jacobian_at(opt, point)
    m = functions_of(opt)
    nnz = Ref{LibBiyos.BIYOS_offset}()
    @test LibBiyos.BIYOS_getngpatrg(opt.mdl, 0, m, nnz) == OK
    cnt = Vector{LibBiyos.BIYOS_offset}(undef, m)
    var = Vector{LibBiyos.BIYOS_index}(undef, nnz[])
    reader = LibBiyos.BIYOS_getgpatrg
    @test reader(opt.mdl, 0, m, nnz[], cnt, var) == OK
    g = Vector{Float64}(undef, nnz[])
    @test LibBiyos.BIYOS_evalg(opt.mdl, point, g) == OK
    dense = zeros(m, length(point))
    funs = reduce(vcat, [fill(k, cnt[k]) for k = 1:m]; init = Int[])
    for (k, j, value) in zip(funs, var, g)
        dense[k, j+1] += value
    end
    return dense
end

function hessian_at(opt, point, w)
    n = length(point)
    nnz = Ref{LibBiyos.BIYOS_offset}()
    @test LibBiyos.BIYOS_getnhpatrg(opt.mdl, 0, n, nnz) == OK
    cnt = Vector{LibBiyos.BIYOS_offset}(undef, n)
    row = Vector{LibBiyos.BIYOS_index}(undef, nnz[])
    reader = LibBiyos.BIYOS_gethpatrg
    @test reader(opt.mdl, 0, n, nnz[], cnt, row) == OK
    h = Vector{Float64}(undef, nnz[])
    @test LibBiyos.BIYOS_evalh(opt.mdl, point, w, h) == OK
    dense = zeros(n, n)
    cols = reduce(vcat, [fill(j, cnt[j]) for j = 1:n]; init = Int[])
    for (j, i, value) in zip(cols, row, h)
        dense[i+1, j] += value
        if i + 1 != j
            dense[j, i+1] += value
        end
    end
    return dense
end

function product_at(opt, point, w, v)
    hv = Vector{Float64}(undef, length(point))
    @test LibBiyos.BIYOS_evalhv(opt.mdl, point, w, v, hv) == OK
    return hv
end

const STEP = cbrt(eps(Float64))

function differences(f, point)
    columns = map(eachindex(point)) do j
        e = zeros(length(point))
        e[j] = STEP
        return (f(point + e) - f(point - e)) / (2STEP)
    end
    return reduce(hcat, columns)
end

mutable struct Broken <: MOI.AbstractNLPEvaluator
    place::Symbol
end

function broken_at(broken::Broken, place)
    if broken.place == place
        throw(Failure())
    end
    return nothing
end

MOI.features_available(::Broken) = [:Grad, :Jac]
MOI.initialize(::Broken, features) = nothing
MOI.jacobian_structure(::Broken) = [(1, 1)]

function MOI.eval_objective(broken::Broken, x)
    broken_at(broken, :objective)
    return (x[1] - 2.0)^2
end

function MOI.eval_objective_gradient(broken::Broken, g, x)
    broken_at(broken, :gradient)
    g[1] = 2.0 * (x[1] - 2.0)
    return nothing
end

function MOI.eval_constraint(broken::Broken, g, x)
    broken_at(broken, :constraint)
    g[1] = x[1]^2
    return nothing
end

function MOI.eval_constraint_jacobian(broken::Broken, J, x)
    broken_at(broken, :jacobian)
    J[1] = 2.0 * x[1]
    return nothing
end

struct Stray <: MOI.AbstractNLPEvaluator
    jacobian::Vector{Tuple{Int,Int}}
    hessian::Vector{Tuple{Int,Int}}
end

MOI.features_available(::Stray) = [:Grad, :Jac, :Hess]
MOI.initialize(::Stray, features) = nothing
MOI.jacobian_structure(stray::Stray) = stray.jacobian
MOI.hessian_lagrangian_structure(stray::Stray) = stray.hessian

const WITHIN = MOI.NLPBoundsPair(0.0, 1.0)

const STRAYS = [
    "column" => MOI.NLPBlockData([WITHIN], Stray([(1, 3)], []), false),
    "Hessian" =>
        MOI.NLPBlockData([WITHIN], Stray([(1, 1)], [(3, 3)]), true),
    "bounds" => MOI.NLPBlockData(
        [MOI.NLPBoundsPair(NaN, 1.0)],
        Stray([(1, 1)], []),
        false,
    ),
]

function empty_blocks(x)
    expression = MOI.Nonlinear.Model()
    MOI.Nonlinear.add_expression(expression, nl(:exp, x[1]))
    cleared = MOI.Nonlinear.Model()
    MOI.Nonlinear.set_objective(cleared, nl(:exp, x[1]))
    MOI.Nonlinear.set_objective(cleared, nothing)
    mode = MOI.Nonlinear.SparseReverseMode()
    return [
        MOI.NLPBlockData(MOI.Nonlinear.Evaluator(expression, mode, x)),
        MOI.NLPBlockData(MOI.Nonlinear.Evaluator(cleared, mode, x)),
        MOI.NLPBlockData([], evaluator_of(x, nothing, []), false),
    ]
end

const OUTSIDE = [
    (x -> nl(:-, x, nl(:log, x)), -1.0),
    (x -> nl(:+, nl(:^, nl(:-, x, 2.0), 2), nl(:sqrt, nl(:-, x, 1.0))), 0.5),
    (x -> nl(:sqrt, nl(:-, -1.0, nl(:^, x, 2))), 0.0),
]

function status_at(f, start, block)
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.set(opt, MOI.VariablePrimalStart(), x, start)
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    if block
        evaluator = evaluator_of([x], f(x), [])
        MOI.set(opt, MOI.NLPBlock(), MOI.NLPBlockData(evaluator))
    else
        MOI.set(opt, MOI.ObjectiveFunction{Nonlinear}(), f(x))
    end
    MOI.optimize!(opt)
    return MOI.get(opt, MOI.TerminationStatus())
end

@testset "nonlinear support" begin
    opt = silent_optimizer()
    @test MOI.supports_constraint(opt, Nonlinear, MOI.LessThan{Float64})
    @test MOI.supports_constraint(opt, Nonlinear, MOI.Interval{Float64})
    @test MOI.supports(opt, MOI.ObjectiveFunction{Nonlinear}())
    @test MOI.supports(opt, MOI.NLPBlock())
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

function scaled(x)
    first = nl(:*, 4.0x[1], x[1])
    mixed = nl(:*, 2.0x[1], x[2])
    second = nl(:^, nl(:-, x[2]), 2)
    return nl(:+, first, mixed, second)
end

function grouped(x)
    first = nl(:*, 4.0, nl(:*, x[1], x[1]))
    mixed = nl(:*, 2.0, nl(:*, x[1], x[2]))
    return nl(:+, first, mixed, nl(:*, x[2], x[2]))
end

function minimum_of(form)
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    MOI.add_constraint(opt, 1.0x[1] + 1.0x[2], MOI.GreaterThan(1.0))
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    MOI.set(opt, MOI.ObjectiveFunction{Nonlinear}(), form(x))
    fun = Biyos.objective_function(opt)
    terms = Biyos.quadratic_entries(opt, fun)
    @test terms == ([0, 0, 1], [0, 1, 1], [4.0, 2.0, 1.0])
    @test Biyos.expression_of(opt, fun) === nothing
    MOI.optimize!(opt)
    status = MOI.get(opt, MOI.TerminationStatus())
    return status, MOI.get(opt, MOI.ObjectiveValue())
end

@testset "scaled factors" begin
    @test minimum_of(scaled) == minimum_of(grouped)
end

@testset "two paths agree on $name" for (name, case) in (
    "Rosenbrock" => ROSENBROCK,
    "HS071" => HS071,
)
    expressions = solution_of(expressions_model(case))
    block = solution_of(block_model(case))
    @test expressions ≈ case.solution atol = 1e-5
    @test block ≈ expressions atol = 1e-6
end

@testset "block derivatives" begin
    opt, x = block_model(HS071)
    point = [1.5, 4.0, 3.5, 1.2]
    expected = differences(p -> values_at(opt, p), point)
    @test jacobian_at(opt, point) ≈ expected atol = 1e-6
    w = [0.0, 1.0, 0.7, -0.3]
    lagrangian = p -> jacobian_at(opt, p)' * w
    expected = differences(lagrangian, point)
    @test hessian_at(opt, point, w) ≈ expected atol = 1e-5
    v = [0.5, -1.0, 2.0, 0.3]
    @test product_at(opt, point, w, v) ≈ hessian_at(opt, point, w) * v
    reference, _ = expressions_model(HS071)
    @test values_at(opt, point)[2:end] ≈ values_at(reference, point)
end

@testset "rows beside a block" begin
    opt = silent_optimizer()
    x = variables_of(opt, HS071)
    first = MOI.add_constraint(opt, 1.0x[1] + 1.0x[2], MOI.LessThan(9.0))
    MOI.set(opt, MOI.NLPBlock(), block_of(x, HS071))
    second = MOI.add_constraint(opt, 1.0x[3], MOI.GreaterThan(0.5))
    MOI.delete(opt, first)
    @test !MOI.is_valid(opt, first)
    @test MOI.is_valid(opt, second)
    @test MOI.get(opt, MOI.ConstraintFunction(), second) ≈ 1.0x[3]
    @test MOI.get(opt, MOI.ConstraintSet(), second) == MOI.GreaterThan(0.5)
    Affine = MOI.ScalarAffineFunction{Float64}
    @test MOI.get(
        opt,
        MOI.NumberOfConstraints{Affine,MOI.LessThan{Float64}}(),
    ) == 0
    present = MOI.get(opt, MOI.ListOfConstraintTypesPresent())
    @test Set(present) == Set([
        (Affine, MOI.GreaterThan{Float64}),
        (MOI.VariableIndex, MOI.GreaterThan{Float64}),
        (MOI.VariableIndex, MOI.LessThan{Float64}),
    ])
    @test rows_held(opt) == 3
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.LOCALLY_SOLVED
    @test MOI.get.(opt, MOI.VariablePrimal(), x) ≈ HS071.solution atol = 1e-5
    @test length(MOI.get(opt, MOI.NLPBlockDual())) == 2
    @test MOI.get(opt, MOI.ConstraintDual(), second) ≈ 0.0 atol = 1e-6
    MOI.set(opt, MOI.NLPBlock(), block_of(x, HS071))
    @test rows_held(opt) == 3
    @test MOI.get(opt, MOI.ConstraintSet(), second) == MOI.GreaterThan(0.5)
    MOI.optimize!(opt)
    @test MOI.get.(opt, MOI.VariablePrimal(), x) ≈ HS071.solution atol = 1e-5
end

@testset "block objective" begin
    opt, x = block_model(ROSENBROCK)
    affine = 1.0x[1]
    MOI.set(opt, MOI.ObjectiveFunction{typeof(affine)}(), affine)
    @test MOI.get(opt, MOI.ObjectiveFunction{typeof(affine)}()) ≈ affine
    @test solution_of((opt, x)) ≈ ROSENBROCK.solution atol = 1e-5
    disk = [(nl(:+, nl(:^, x[1], 2), nl(:^, x[2], 2)), MOI.LessThan(2.0))]
    evaluator = evaluator_of(x, nothing, disk)
    MOI.set(opt, MOI.NLPBlock(), MOI.NLPBlockData(evaluator))
    @test solution_of((opt, x)) ≈ [-sqrt(2.0), 0.0] atol = 1e-5
end

@testset "empty block" for k = 1:3
    opt, x = block_model(HS071)
    MOI.set(opt, MOI.NLPBlock(), empty_blocks(x)[k])
    @test !(MOI.NLPBlock() in MOI.get(opt, MOI.ListOfModelAttributesSet()))
    @test_throws MOI.GetAttributeNotAllowed MOI.get(opt, MOI.NLPBlock())
    @test rows_held(opt) == 0
    @test functions_of(opt) == 1
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.OPTIMAL
end

@testset "refused first block, $name" for (name, stray) in STRAYS
    opt, x = expressions_model(ROSENBROCK)
    @test_throws ErrorException MOI.set(opt, MOI.NLPBlock(), stray)
    @test_throws MOI.GetAttributeNotAllowed MOI.get(opt, MOI.NLPBlock())
    @test rows_held(opt) == 0
    @test functions_of(opt) == 1
    @test solution_of((opt, x)) ≈ ROSENBROCK.solution atol = 1e-5
end

@testset "refused block, $name" for (name, stray) in STRAYS
    opt, x = block_model(ROSENBROCK)
    held = MOI.get(opt, MOI.NLPBlock())
    @test_throws ErrorException MOI.set(opt, MOI.NLPBlock(), stray)
    @test MOI.get(opt, MOI.NLPBlock()) === held
    @test rows_held(opt) == 0
    @test functions_of(opt) == 2
    @test solution_of((opt, x)) ≈ ROSENBROCK.solution atol = 1e-5
    disk = [(nl(:+, nl(:^, x[1], 2), nl(:^, x[2], 2)), MOI.LessThan(2.0))]
    evaluator = evaluator_of(x, nl(:+, x[1], x[2]), disk)
    MOI.set(opt, MOI.NLPBlock(), MOI.NLPBlockData(evaluator))
    @test solution_of((opt, x)) ≈ [-1.0, -1.0] atol = 1e-5
end

@testset "undefined point" for (f, start) in OUTSIDE
    expressions = status_at(f, start, false)
    @test status_at(f, start, true) == expressions
    @test expressions != MOI.LOCALLY_SOLVED
end

@testset "unset block" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.GreaterThan(1.0))
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    affine = 1.0x
    MOI.set(opt, MOI.ObjectiveFunction{typeof(affine)}(), affine)
    @test_throws MOI.GetAttributeNotAllowed MOI.get(opt, MOI.NLPBlock())
    MOI.optimize!(opt)
    @test_throws MOI.GetAttributeNotAllowed MOI.get(opt, MOI.NLPBlockDual())
end

@testset "block objective without a sense" begin
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.Interval(0.0, 10.0))
    MOI.set(opt, MOI.VariablePrimalStart(), x, 5.0)
    objective = nl(:+, nl(:^, nl(:-, x, 2.0), 2), 1.0)
    evaluator = evaluator_of([x], objective, [])
    MOI.set(opt, MOI.NLPBlock(), MOI.NLPBlockData(evaluator))
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.LOCALLY_SOLVED
    @test MOI.get(opt, MOI.ObjectiveValue()) ≈ 0.0 atol = 1e-9
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    @test solution_of((opt, [x])) ≈ [2.0] atol = 1e-5
    MOI.set(opt, MOI.ObjectiveSense(), MOI.FEASIBILITY_SENSE)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.ObjectiveValue()) ≈ 0.0 atol = 1e-9
end

@testset "unused block $place" for place in (:objective, :gradient)
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.set(opt, MOI.VariablePrimalStart(), x, 3.0)
    data = MOI.NLPBlockData([WITHIN], Broken(place), true)
    MOI.set(opt, MOI.NLPBlock(), data)
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.TerminationStatus()) == MOI.LOCALLY_SOLVED
end

@testset "evaluator error in the $place" for place in (
    :objective,
    :gradient,
    :constraint,
    :jacobian,
)
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MIN_SENSE)
    MOI.set(opt, MOI.VariablePrimalStart(), x, 0.5)
    broken = Broken(place)
    MOI.set(opt, MOI.NLPBlock(), MOI.NLPBlockData([WITHIN], broken, true))
    @test_throws Failure MOI.optimize!(opt)
    broken.place = :nowhere
    @test solution_of((opt, [x])) ≈ [1.0] atol = 1e-5
end

@testset "used variable" begin
    opt = silent_optimizer()
    x = MOI.add_variables(opt, 2)
    c = MOI.add_constraint(opt, nl(:exp, x[1]), MOI.LessThan(2.0))
    MOI.set(opt, MOI.Silent(), false)
    refusal = @test_logs @test_throws MOI.DeleteNotAllowed MOI.delete(opt, x[1])
    @test refusal.value.index == x[1]
    @test_throws MOI.DeleteNotAllowed MOI.delete(opt, x)
    @test all(MOI.is_valid.(opt, x))
    MOI.delete(opt, x[2])
    @test value_of(MOI.get(opt, MOI.ConstraintFunction(), c), x, [0.3, 0.0]) ≈
          exp(0.3)
    opt, x = block_model(ROSENBROCK)
    @test_throws MOI.DeleteNotAllowed MOI.delete(opt, x[1])
    @test solution_of((opt, x)) ≈ ROSENBROCK.solution atol = 1e-5
end
