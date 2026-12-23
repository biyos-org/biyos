import MathOptInterface as MOI

const UNSUPPORTED =
    Any[MOI.ConstraintBasisStatus, MOI.VariableBasisStatus, MOI.ObjectiveBound]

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

const LOCAL_VERDICT = ["test_linear_INFEASIBLE", "test_linear_INFEASIBLE_2"]

const NOWHERE_DEFINED = ["test_nonlinear_invalid"]

const GLOBAL_OPTIMUM = [
    "test_constraint_qcp_duplicate_diagonal",
    "test_linear_Interval_inactive",
    "test_linear_VariablePrimalStart_partial",
    "test_linear_add_constraints",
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
    "test_quadratic_nonconvex_constraint_basic",
    "test_variable_solve_with_lowerbound",
    "test_variable_solve_with_upperbound",
]

const MIXED_CLAIM = [
    "test_linear_integration_delete_variables",
    "test_linear_integration_modification",
    "test_objective_qp_ObjectiveFunction_edge_cases",
    "test_quadratic_nonhomogeneous",
]

const TIGHT_GAP = ["gaptol_rel" => 1e-13]

exact(names) = [Regex("^$name\$") for name in names]

function suite(
    infeasible,
    optimal = MOI.LOCALLY_SOLVED;
    options = [],
    selected...,
)
    opt = silent_optimizer()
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
    excluded = [LOCAL_VERDICT; claims; NOWHERE_DEFINED; waiting]
    suite(MOI.INFEASIBLE; exclude = exact(excluded))
    suite(MOI.LOCALLY_INFEASIBLE; include = exact(LOCAL_VERDICT))
    suite(MOI.INFEASIBLE, MOI.OPTIMAL; include = exact(GLOBAL_OPTIMUM))
    suite(MOI.INFEASIBLE; options = TIGHT_GAP, include = exact(MIXED_CLAIM))
end
