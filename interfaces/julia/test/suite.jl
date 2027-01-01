import MathOptInterface as MOI

const UNSUPPORTED = Any[MOI.ConstraintBasisStatus, MOI.VariableBasisStatus]

const WAITING = (
    divergence_test = [
        "test_linear_DUAL_INFEASIBLE",
        "test_linear_DUAL_INFEASIBLE_2",
        "test_solve_TerminationStatus_DUAL_INFEASIBLE",
    ],
    unit_certificate = [
        "test_infeasible_MAX_SENSE",
        "test_infeasible_MAX_SENSE_offset",
        "test_infeasible_affine_MAX_SENSE",
        "test_infeasible_affine_MAX_SENSE_offset",
    ],
    residual_repair = ["test_linear_inactive_bounds"],
)

const NOWHERE_DEFINED = ["test_nonlinear_invalid"]

const PAIRED_EXPRESSION = ["test_basic_VectorQuadraticFunction_Complements"]

const GLOBAL_OPTIMUM = [
    "test_constraint_ZeroOne_bounds",
    "test_constraint_ZeroOne_bounds_2",
    "test_constraint_qcp_duplicate_diagonal",
    "test_constraint_qcp_duplicate_off_diagonal",
    "test_linear_FEASIBILITY_SENSE",
    "test_linear_Interval_inactive",
    "test_linear_VariablePrimalStart_partial",
    "test_linear_add_constraints",
    "test_linear_integer_integration",
    "test_linear_integer_knapsack",
    "test_linear_integer_solve_twice",
    "test_linear_integration",
    "test_linear_integration_2",
    "test_linear_integration_Interval",
    "test_modification_coef_scalar_objective",
    "test_modification_const_scalar_objective",
    "test_modification_set_singlevariable_lessthan",
    "test_modification_transform_singlevariable_lessthan",
    "test_nonlinear_expression_overrides_objective",
    "test_nonlinear_with_scalar_quadratic_function_with_off_diag",
    "test_objective_ObjectiveFunction_blank",
    "test_objective_ObjectiveFunction_constant",
    "test_objective_ObjectiveFunction_duplicate_terms",
    "test_objective_qp_ObjectiveFunction_zero_ofdiag",
    "test_quadratic_nonconvex_constraint_basic",
    "test_solve_ObjectiveBound_MAX_SENSE_IP",
    "test_solve_ObjectiveBound_MAX_SENSE_LP",
    "test_solve_ObjectiveBound_MIN_SENSE_IP",
    "test_solve_ObjectiveBound_MIN_SENSE_LP",
    "test_variable_solve_Integer_with_lower_bound",
    "test_variable_solve_Integer_with_upper_bound",
    "test_variable_solve_ZeroOne_with_0_upper_bound",
    "test_variable_solve_ZeroOne_with_1_lower_bound",
    "test_variable_solve_ZeroOne_with_bounds_then_delete",
    "test_variable_solve_ZeroOne_with_upper_bound",
    "test_variable_solve_with_lowerbound",
    "test_variable_solve_with_upperbound",
]

const MIXED_CLAIM = [
    "test_linear_integration_delete_variables",
    "test_linear_integration_modification",
    "test_objective_qp_ObjectiveFunction_edge_cases",
    "test_quadratic_nonhomogeneous",
]

const BRIDGED = ["test_linear_Semicontinuous_integration"]

const CERTIFIED = [
    "test_solve_DualStatus_INFEASIBILITY_CERTIFICATE_EqualTo_lower",
    "test_solve_DualStatus_INFEASIBILITY_CERTIFICATE_EqualTo_upper",
    "test_solve_DualStatus_INFEASIBILITY_CERTIFICATE_GreaterThan",
    "test_solve_DualStatus_INFEASIBILITY_CERTIFICATE_Interval_lower",
    "test_solve_DualStatus_INFEASIBILITY_CERTIFICATE_Interval_upper",
    "test_solve_DualStatus_INFEASIBILITY_CERTIFICATE_LessThan",
    "test_solve_DualStatus_INFEASIBILITY_CERTIFICATE_VariableIndex_LessThan",
]

const PROVING = ["presolve" => false, "gaptol_rel" => 1e-6]
const UNPROPAGATED = ["prop_tighten" => false]

exact(names) = [Regex("^$name\$") for name in names]

function suite(
    infeasible,
    optimal = MOI.LOCALLY_SOLVED;
    opt = silent_optimizer(),
    options = [],
    selected...,
)
    for (name, value) in options
        MOI.set(opt, MOI.RawOptimizerAttribute(name), value)
    end
    config = MOI.Test.Config(;
        atol = 1e-6,
        rtol = 1e-6,
        optimal_status = optimal,
        infeasible_status = infeasible,
        exclude = UNSUPPORTED,
    )
    MOI.Test.runtests(opt, config; exclude_tests_after = v"1.56.1", selected...)
    return nothing
end

@testset "MathOptInterface" begin
    waiting = reduce(vcat, WAITING)
    claims = [GLOBAL_OPTIMUM; MIXED_CLAIM]
    refused = [NOWHERE_DEFINED; PAIRED_EXPRESSION]
    excluded = [claims; refused; waiting]
    suite(MOI.INFEASIBLE; exclude = exact(excluded))
    suite(MOI.INFEASIBLE, MOI.OPTIMAL; include = exact(GLOBAL_OPTIMUM))
    suite(
        MOI.INFEASIBLE,
        MOI.OPTIMAL;
        options = PROVING,
        include = exact(MIXED_CLAIM),
    )
    bridged = bridged_optimizer()
    suite(MOI.INFEASIBLE; opt = bridged, include = exact(BRIDGED))
    suite(MOI.INFEASIBLE; options = UNPROPAGATED, include = exact(CERTIFIED))
end
