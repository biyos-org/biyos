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
)

const LOCAL_VERDICT = ["test_linear_INFEASIBLE", "test_linear_INFEASIBLE_2"]

const NOWHERE_DEFINED = ["test_nonlinear_invalid"]

exact(names) = [Regex("^$name\$") for name in names]

function suite(infeasible_status; selected...)
    opt = silent_optimizer()
    config = MOI.Test.Config(;
        atol = 1e-6,
        rtol = 1e-6,
        optimal_status = MOI.LOCALLY_SOLVED,
        infeasible_status,
        exclude = UNSUPPORTED,
    )
    MOI.Test.runtests(opt, config; exclude_tests_after = v"1.56.1", selected...)
    return nothing
end

@testset "MathOptInterface" begin
    excluded = [LOCAL_VERDICT; NOWHERE_DEFINED; reduce(vcat, WAITING)]
    suite(MOI.INFEASIBLE; exclude = exact(excluded))
    suite(MOI.LOCALLY_INFEASIBLE; include = exact(LOCAL_VERDICT))
end
