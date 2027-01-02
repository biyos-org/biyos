include(FetchContent)

FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
    SYSTEM)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

function(biyos_add_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE GTest::gtest_main)
    target_compile_features(${name} PRIVATE cxx_std_20)
    target_compile_definitions(${name} PRIVATE
        BIYOS_EXPECTED_VERSION="${PROJECT_VERSION}")
    set_target_properties(${name} PROPERTIES CXX_EXTENSIONS OFF)
    biyos_set_warnings(${name})
    gtest_discover_tests(${name} DISCOVERY_TIMEOUT 60 PROPERTIES TIMEOUT 120)
endfunction()

biyos_add_test(test_core
    core/basis/test_status.cpp
    core/bricks/test_registry.cpp
    core/env/test_check.cpp
    core/env/test_env.cpp
    core/env/test_error.cpp
    core/env/test_fault.cpp
    core/env/test_mode.cpp
    core/env/test_pool.cpp
    core/env/test_status.cpp
    core/env/test_thread.cpp
    core/env/test_version.cpp
    core/events/test_deliveries.cpp
    core/events/test_events.cpp
    core/events/test_format.cpp
    core/events/test_hooks.cpp
    core/events/test_records.cpp
    core/memory/test_room.cpp
    core/memory/test_slice.cpp
    core/memory/test_usage.cpp
    core/numeric/test_exact.cpp
    core/numeric/test_finite.cpp
    core/numeric/test_identical.cpp
    core/numeric/test_larger.cpp
    core/numeric/test_lesser.cpp
    core/numeric/test_numbers.cpp
    core/options/test_choices.cpp
    core/options/test_flags.cpp
    core/options/test_options.cpp
    core/options/test_settings.cpp
    core/options/test_tolerances.cpp
    core/stopping/test_certificate.cpp
    core/stopping/test_complements.cpp
    core/stopping/test_feasibility.cpp
    core/stopping/test_gap.cpp
    core/stopping/test_global.cpp
    core/stopping/test_limits.cpp
    core/stopping/test_measures.cpp
    core/stopping/test_optgap.cpp
    core/stopping/test_preset.cpp
    core/stopping/test_stopping.cpp
    core/stopping/test_strong.cpp
    core/text/test_bignum.cpp
    core/text/test_chars.cpp
    core/text/test_name.cpp
    core/text/test_strings.cpp
    core/text/test_text.cpp
    core/text/test_utf8.cpp
    core/timing/test_clock.cpp
    core/timing/test_timer.cpp
    core/triangle/test_triangle.cpp
    utils/exact.cpp
    utils/tally.cpp)
target_include_directories(test_core PRIVATE core/utils utils)
target_link_libraries(test_core PRIVATE biyos_internal)

biyos_add_test(test_allocation
    cones/test_allocation.cpp
    cones/utils/points.cpp
    core/memory/test_allocation.cpp
    core/stopping/test_allocation.cpp
    core/utils/allocations.cpp
    expr/test_allocation.cpp
    io/test_allocation.cpp
    ipm/test_allocation.cpp
    ipm/utils/quadratic.cpp
    ipm/utils/sparse.cpp
    linalg/dense/test_allocation.cpp
    linalg/factor/test_allocation.cpp
    linalg/lu/test_allocation.cpp
    linalg/lu/utils/basis.cpp
    linalg/lu/utils/bounds.cpp
    linalg/lu/utils/dense.cpp
    linalg/lu/utils/growth.cpp
    linalg/numeric/test_allocation.cpp
    linalg/utils/draws.cpp
    linalg/utils/entries.cpp
    linalg/utils/graphs.cpp
    linalg/utils/systems/star.cpp
    linalg/utils/systems/systems.cpp
    model/evaluation/test_allocation.cpp
    model/test_allocation.cpp
    presolve/test_allocation.cpp
    presolve/utils/corner.cpp
    presolve/utils/lines.cpp
    presolve/utils/registered.cpp
    presolve/utils/sides.cpp
    relax/test_allocation.cpp
    simplex/basis/test_allocation.cpp
    simplex/test_allocation.cpp
    simplex/utils/bases.cpp
    simplex/utils/programs.cpp
    simplex/utils/runner.cpp
    solver/search/test_allocation.cpp
    solver/search/utils/mixed.cpp
    solver/search/utils/rig.cpp
    solver/test_allocation.cpp
    solver/utils/adapted.cpp
    solver/utils/bound.cpp
    solver/utils/models.cpp
    tree/test_allocation.cpp
    tree/utils/explorers.cpp)
target_include_directories(test_allocation PRIVATE cones/utils core/utils ipm/utils linalg/lu/utils linalg/utils linalg/utils/systems presolve/utils simplex/utils solver/search/utils solver/utils tree/utils utils)
target_link_libraries(test_allocation PRIVATE biyos_internal)

add_library(local_name OBJECT EXCLUDE_FROM_ALL core/text/local_name.cpp)
target_link_libraries(local_name PRIVATE biyos_internal)
add_test(NAME NameTest.LocalBuffer
    COMMAND ${CMAKE_COMMAND} --build ${PROJECT_BINARY_DIR}
        --target local_name --config $<CONFIG>)
set_tests_properties(NameTest.LocalBuffer PROPERTIES
    PASS_REGULAR_EXPRESSION "constant expression")

biyos_add_test(test_expr
    expr/analysis/curvature/draws.cpp
    expr/analysis/curvature/test_angle.cpp
    expr/analysis/curvature/test_bends.cpp
    expr/analysis/curvature/test_curvature.cpp
    expr/analysis/curvature/test_domain.cpp
    expr/analysis/curvature/test_outline.cpp
    expr/analysis/curvature/test_segments.cpp
    expr/analysis/curvature/test_waves.cpp
    expr/analysis/intervals/test_atan2.cpp
    expr/analysis/intervals/test_enclosure.cpp
    expr/analysis/intervals/test_interval.cpp
    expr/analysis/intervals/test_logic.cpp
    expr/analysis/intervals/test_piecewise.cpp
    expr/analysis/intervals/test_points.cpp
    expr/analysis/intervals/test_reading.cpp
    expr/analysis/intervals/test_unary.cpp
    expr/analysis/narrowing/test_arithmetic.cpp
    expr/analysis/narrowing/test_elementary.cpp
    expr/analysis/narrowing/test_logic.cpp
    expr/analysis/narrowing/test_narrowing.cpp
    expr/analysis/narrowing/test_periodic.cpp
    expr/analysis/narrowing/test_piecewise.cpp
    expr/analysis/narrowing/test_powers.cpp
    expr/analysis/narrowing/test_shaving.cpp
    expr/evaluation/derivatives/test_angle.cpp
    expr/evaluation/derivatives/test_branches.cpp
    expr/evaluation/derivatives/test_derivative.cpp
    expr/evaluation/derivatives/test_joiner.cpp
    expr/evaluation/derivatives/test_lanes.cpp
    expr/evaluation/derivatives/test_memo.cpp
    expr/evaluation/derivatives/test_partials.cpp
    expr/evaluation/derivatives/test_reach.cpp
    expr/evaluation/derivatives/test_slopes.cpp
    expr/evaluation/gradient/test_gradient.cpp
    expr/evaluation/gradient/test_partials.cpp
    expr/evaluation/hessian/test_colored.cpp
    expr/evaluation/hessian/test_coloring.cpp
    expr/evaluation/hessian/test_elements.cpp
    expr/evaluation/hessian/test_hessian.cpp
    expr/evaluation/hessian/test_motion.cpp
    expr/evaluation/hessian/test_pattern.cpp
    expr/evaluation/hessian/test_pushing.cpp
    expr/evaluation/hessian/test_trace.cpp
    expr/evaluation/hessian/test_work.cpp
    expr/evaluation/threads/test_levels.cpp
    expr/evaluation/threads/test_threads.cpp
    expr/evaluation/values/test_arithmetic.cpp
    expr/evaluation/values/test_conditions.cpp
    expr/evaluation/values/test_elementary.cpp
    expr/evaluation/values/test_exponents.cpp
    expr/evaluation/values/test_periodic.cpp
    expr/evaluation/values/test_piecewise.cpp
    expr/evaluation/values/test_powers.cpp
    expr/evaluation/values/test_value.cpp
    expr/forms/test_canonical.cpp
    expr/forms/test_scaling.cpp
    expr/forms/test_terms.cpp
    expr/graph/test_builder.cpp
    expr/graph/test_compact.cpp
    expr/graph/test_graph.cpp
    expr/graph/test_identity.cpp
    expr/graph/test_points.cpp
    expr/graph/test_sharing.cpp
    expr/graph/test_tape.cpp
    expr/graph/test_uses.cpp
    expr/utils/chords.cpp
    expr/utils/curves.cpp
    expr/utils/narrowed.cpp
    expr/utils/reference.cpp
    expr/utils/sampling.cpp)
target_include_directories(test_expr PRIVATE expr/forms/utils expr/utils utils)
target_link_libraries(test_expr PRIVATE biyos_internal)

biyos_add_test(test_cones
    cones/test_cone.cpp
    cones/test_exponential.cpp
    cones/test_kinds.cpp
    cones/test_make.cpp
    cones/test_margin.cpp
    cones/test_near.cpp
    cones/test_scale.cpp
    cones/test_step.cpp
    cones/test_wide.cpp
    cones/utils/harness.cpp
    cones/utils/near.cpp
    cones/utils/noise.cpp
    cones/utils/points.cpp)
target_include_directories(test_cones PRIVATE cones/utils)
target_link_libraries(test_cones PRIVATE biyos_internal)

biyos_add_test(test_model
    model/edits/test_compare.cpp
    model/edits/test_copy.cpp
    model/edits/test_delete.cpp
    model/edits/test_names.cpp
    model/evaluation/test_differences.cpp
    model/evaluation/test_evaluation.cpp
    model/evaluation/test_groups.cpp
    model/evaluation/test_mixed.cpp
    model/evaluation/test_numbering.cpp
    model/evaluation/test_steps.cpp
    model/evaluation/test_threads.cpp
    model/parts/functions/test_callbacks.cpp
    model/parts/functions/test_encoding.cpp
    model/parts/functions/test_expressions.cpp
    model/parts/functions/test_functions.cpp
    model/parts/functions/test_piecewise.cpp
    model/parts/functions/test_quadratic.cpp
    model/parts/functions/test_transpose.cpp
    model/parts/functions/test_unit_powers.cpp
    model/parts/records/test_complements.cpp
    model/parts/records/test_cones.cpp
    model/parts/records/test_constraints.cpp
    model/parts/records/test_indicators.cpp
    model/parts/records/test_objectives.cpp
    model/parts/records/test_special_ordered_sets.cpp
    model/parts/records/test_start.cpp
    model/parts/records/test_variables.cpp
    model/parts/test_nl_file.cpp
    model/parts/test_tolerances.cpp
    model/session/test_routes.cpp
    model/session/test_session.cpp
    model/session/test_stream.cpp
    model/session/test_timer.cpp
    model/session/test_warnings.cpp
    model/test_gather.cpp
    model/test_kinds.cpp
    model/test_linear.cpp)
target_include_directories(test_model PRIVATE core/utils model/utils utils)
target_link_libraries(test_model PRIVATE biyos_internal)

biyos_add_test(test_io
    io/cbf/test_cbf.cpp
    io/cbf/test_coordinates.cpp
    io/cbf/test_faults.cpp
    io/cbf/test_matrices.cpp
    io/cbf/test_refusals.cpp
    io/cbf/test_semidefinite.cpp
    io/cbf/test_write.cpp
    io/mps/test_faults.cpp
    io/mps/test_fixed.cpp
    io/mps/test_leftovers.cpp
    io/mps/test_mps.cpp
    io/mps/test_quadratic.cpp
    io/mps/test_refusals.cpp
    io/mps/test_structure.cpp
    io/mps/test_write.cpp
    io/native/test_faults.cpp
    io/native/test_native.cpp
    io/native/test_random.cpp
    io/native/test_writes.cpp
    io/native/test_words.cpp
    io/nl/test_binary.cpp
    io/nl/test_faults.cpp
    io/nl/test_limits.cpp
    io/nl/test_logical.cpp
    io/nl/test_nl.cpp
    io/nl/test_refusals.cpp
    io/nl/test_sol.cpp
    io/nl/test_structure.cpp
    io/nl/test_write.cpp
    io/test_lines.cpp
    io/test_reproducer.cpp)
target_include_directories(test_io PRIVATE io/cbf/utils io/mps/utils io/native/utils io/nl/utils model/utils utils)
target_link_libraries(test_io PRIVATE biyos_internal)

biyos_add_test(test_ipm
    ipm/barrier/test_barrier.cpp
    ipm/block/test_blocks.cpp
    ipm/block/test_orthant.cpp
    ipm/block/test_response.cpp
    ipm/correct/test_correct.cpp
    ipm/crossing/test_kept.cpp
    ipm/crossing/test_share.cpp
    ipm/form/test_form.cpp
    ipm/form/test_iterate.cpp
    ipm/form/test_relaxation.cpp
    ipm/form/test_residuals.cpp
    ipm/globalize/test_filter.cpp
    ipm/globalize/test_globalize.cpp
    ipm/globalize/test_rest.cpp
    ipm/hessian/test_hessian.cpp
    ipm/kkt/test_kkt.cpp
    ipm/kkt/test_normal.cpp
    ipm/kkt/test_rows.cpp
    ipm/newton/test_leeway.cpp
    ipm/newton/test_products.cpp
    ipm/newton/test_slacks.cpp
    ipm/pairs/test_dynamic.cpp
    ipm/pairs/test_equilibrium.cpp
    ipm/pairs/test_pairs.cpp
    ipm/pairs/test_penalty.cpp
    ipm/restore/test_proof.cpp
    ipm/restore/test_refusals.cpp
    ipm/restore/test_restore.cpp
    ipm/saddle/test_exit.cpp
    ipm/saddle/test_saddle.cpp
    ipm/start/test_start.cpp
    ipm/step/test_step.cpp
    ipm/test_bricks.cpp
    ipm/test_choice.cpp
    ipm/test_deadline.cpp
    ipm/test_engine.cpp
    ipm/test_fallback.cpp
    ipm/test_nonfinite.cpp
    ipm/test_probe.cpp
    ipm/test_solve.cpp
    ipm/test_trial.cpp
    ipm/utils/chain.cpp
    ipm/utils/problems.cpp
    ipm/utils/quadratic.cpp
    ipm/utils/sparse.cpp
    linalg/utils/draws.cpp
    linalg/utils/entries.cpp
    linalg/utils/graphs.cpp
    linalg/utils/wrapped.cpp)
target_include_directories(test_ipm PRIVATE core/utils ipm/crossing/utils ipm/saddle/utils ipm/utils linalg/utils utils)
target_link_libraries(test_ipm PRIVATE biyos_internal)

biyos_add_test(test_linalg
    linalg/test_block.cpp
    linalg/test_columns.cpp
    linalg/test_dense.cpp
    linalg/test_matrix.cpp
    linalg/test_norms.cpp
    linalg/test_order.cpp
    linalg/test_pattern.cpp
    linalg/test_permutation.cpp
    linalg/test_ranges.cpp
    linalg/test_systems.cpp
    linalg/climb/test_drift.cpp
    linalg/climb/test_ladder.cpp
    linalg/dense/test_cholesky.cpp
    linalg/dense/test_interchange.cpp
    linalg/dense/test_parts.cpp
    linalg/dense/test_spectrum.cpp
    linalg/dense/test_tile.cpp
    linalg/factor/test_bricks.cpp
    linalg/factor/test_factor.cpp
    linalg/factor/test_lapack.cpp
    linalg/factor/test_multifrontal.cpp
    linalg/factor/test_refined.cpp
    linalg/factor/test_report.cpp
    linalg/factor/test_role.cpp
    linalg/factor/utils/factors.cpp
    linalg/factor/utils/solutions.cpp
    linalg/factor/utils/spy.cpp
    linalg/front/test_exchanges.cpp
    linalg/front/test_refusals.cpp
    linalg/front/test_step.cpp
    linalg/front/test_turns.cpp
    linalg/front/test_window.cpp
    linalg/kernel/test_kernel.cpp
    linalg/kernel/test_tiled.cpp
    linalg/lu/test_growth.cpp
    linalg/lu/test_lu.cpp
    linalg/lu/test_segments.cpp
    linalg/lu/test_update.cpp
    linalg/lu/utils/backward.cpp
    linalg/lu/utils/basis.cpp
    linalg/lu/utils/bounds.cpp
    linalg/lu/utils/dense.cpp
    linalg/lu/utils/entering.cpp
    linalg/lu/utils/growth.cpp
    linalg/lu/utils/state.cpp
    linalg/numeric/solve/test_cut.cpp
    linalg/numeric/solve/test_residue.cpp
    linalg/numeric/solve/test_sweep.cpp
    linalg/numeric/solve/test_work.cpp
    linalg/numeric/test_budget.cpp
    linalg/numeric/test_entries.cpp
    linalg/numeric/test_split.cpp
    linalg/numeric/test_stack.cpp
    linalg/numeric/test_store.cpp
    linalg/numeric/test_tally.cpp
    linalg/scale/test_ruiz.cpp
    linalg/scale/test_scale.cpp
    linalg/shelves/test_layout.cpp
    linalg/shelves/test_pending.cpp
    linalg/shelves/test_quota.cpp
    linalg/shelves/test_reserve.cpp
    linalg/order/test_matched.cpp
    linalg/pivot/test_contract.cpp
    linalg/pivot/test_delays.cpp
    linalg/pivot/test_pivot.cpp
    linalg/pivot/test_quasidefinite.cpp
    linalg/pivot/test_threshold.cpp
    linalg/pivot/test_weak.cpp
    linalg/pivot/utils/harness.cpp
    linalg/product/test_absorb.cpp
    linalg/product/test_product.cpp
    linalg/quotient/test_elimination.cpp
    linalg/quotient/test_estimates.cpp
    linalg/quotient/test_externals.cpp
    linalg/quotient/test_graph.cpp
    linalg/quotient/test_groups.cpp
    linalg/quotient/test_marks.cpp
    linalg/quotient/test_queue.cpp
    linalg/quotient/test_reads.cpp
    linalg/quotient/test_twins.cpp
    linalg/quotient/test_watches.cpp
    linalg/refine/test_refine.cpp
    linalg/refine/test_settle.cpp
    linalg/residual/test_backward.cpp
    linalg/residual/test_judge.cpp
    linalg/residual/test_krylov.cpp
    linalg/residual/test_residual.cpp
    linalg/residual/test_symmetric.cpp
    linalg/symbolic/columns/test_adjacency.cpp
    linalg/symbolic/columns/test_counts.cpp
    linalg/symbolic/columns/test_etree.cpp
    linalg/symbolic/test_assembly.cpp
    linalg/symbolic/test_flops.cpp
    linalg/symbolic/test_forest.cpp
    linalg/symbolic/test_fronts.cpp
    linalg/symbolic/test_merge.cpp
    linalg/symbolic/test_sources.cpp
    linalg/symbolic/test_stack.cpp
    linalg/symbolic/test_statistics.cpp
    linalg/symbolic/test_supernodes.cpp
    linalg/symbolic/test_symbolic.cpp
    linalg/vector/test_axpy.cpp
    linalg/vector/test_blend.cpp
    linalg/vector/test_dot.cpp
    linalg/vector/test_draw.cpp
    linalg/vector/test_norm.cpp
    linalg/utils/draws.cpp
    linalg/utils/elimination/elimination.cpp
    linalg/utils/entries.cpp
    linalg/utils/graphs.cpp
    linalg/utils/symbolic/blocks.cpp
    linalg/utils/symbolic/cases.cpp
    linalg/utils/symbolic/exact.cpp
    linalg/utils/symbolic/simulation.cpp
    linalg/utils/systems/chain.cpp
    linalg/utils/systems/spectrum.cpp
    linalg/utils/systems/star.cpp
    linalg/utils/systems/systems.cpp
    linalg/utils/systems/twig.cpp
    linalg/utils/tiles/front.cpp
    linalg/utils/tiles/naive.cpp
    linalg/utils/tiles/sources.cpp
    linalg/utils/tiles/tiles.cpp)
target_include_directories(test_linalg PRIVATE core/utils linalg/factor/utils linalg/lu/utils linalg/pivot/utils linalg/utils linalg/utils/systems model/utils utils)
target_link_libraries(test_linalg PRIVATE biyos_internal)

biyos_add_test(test_solver
    linalg/utils/wrapped.cpp
    presolve/utils/conflicts.cpp
    presolve/utils/lines.cpp
    solver/bound/test_dropped.cpp
    solver/bound/test_dual.cpp
    solver/bound/test_infeasible.cpp
    solver/bound/test_lifted.cpp
    solver/bound/test_node.cpp
    solver/bound/test_nonlinear.cpp
    solver/bound/test_open.cpp
    solver/bound/test_rounding.cpp
    solver/bound/test_underflow.cpp
    solver/claim/test_bound.cpp
    solver/claim/test_claimant.cpp
    solver/claim/test_closing.cpp
    solver/claim/test_crossing.cpp
    solver/claim/test_repaired.cpp
    solver/claim/test_saddle.cpp
    solver/claim/test_sparse.cpp
    solver/claim/test_undefined.cpp
    solver/enclosures/test_edges.cpp
    solver/enclosures/test_kinks.cpp
    solver/enclosures/test_point.cpp
    solver/enclosures/test_random.cpp
    solver/lp/test_form.cpp
    solver/mpcc/test_claim.cpp
    solver/mpcc/test_lift.cpp
    solver/mpcc/test_measure.cpp
    solver/mpcc/test_solve.cpp
    solver/pinned/test_defined.cpp
    solver/pinned/test_ending.cpp
    solver/pinned/test_fit.cpp
    solver/pinned/test_standing.cpp
    solver/pinned/test_vacant.cpp
    solver/presolve/test_free.cpp
    solver/presolve/test_presolve.cpp
    solver/presolve/test_presolved.cpp
    solver/propagate/test_solve.cpp
    solver/ray/test_corrected.cpp
    solver/ray/test_farkas.cpp
    solver/ray/test_ray.cpp
    solver/ray/test_refute.cpp
    solver/search/utils/mixed.cpp
    solver/start/test_far.cpp
    solver/start/test_rough.cpp
    solver/test_audit.cpp
    solver/test_extents.cpp
    solver/test_lagrangian.cpp
    solver/test_point.cpp
    solver/test_problem.cpp
    solver/test_refuse.cpp
    solver/test_solve.cpp
    solver/test_verify.cpp
    solver/utils/adapted.cpp
    solver/utils/bound.cpp
    solver/utils/convex.cpp
    solver/utils/derivatives.cpp
    solver/utils/equilibrium.cpp
    solver/utils/far.cpp
    solver/utils/formula.cpp
    solver/utils/models.cpp
    solver/utils/pinned.cpp
    utils/exact.cpp)
target_include_directories(test_solver PRIVATE linalg/utils model/utils presolve/utils solver/search/utils solver/utils utils)
target_link_libraries(test_solver PRIVATE biyos_internal)

biyos_add_test(test_search
    solver/search/test_boxed.cpp
    solver/search/test_candidate.cpp
    solver/search/test_exact.cpp
    solver/search/test_explorer.cpp
    solver/search/test_integer.cpp
    solver/search/test_lattice.cpp
    solver/search/test_node.cpp
    solver/search/test_oracle.cpp
    solver/search/test_root.cpp
    solver/search/utils/mixed.cpp
    solver/search/utils/oracle.cpp
    solver/search/utils/rig.cpp
    solver/search/utils/timed.cpp
    solver/utils/models.cpp)
target_include_directories(test_search PRIVATE model/utils solver/search/utils solver/utils utils)
target_link_libraries(test_search PRIVATE biyos_internal)

biyos_add_test(test_simplex
    linalg/lu/utils/basis.cpp
    linalg/lu/utils/bounds.cpp
    linalg/lu/utils/dense.cpp
    linalg/lu/utils/growth.cpp
    linalg/utils/draws.cpp
    simplex/basis/test_basis.cpp
    simplex/basis/test_factor.cpp
    simplex/basis/test_repair.cpp
    simplex/dual/test_bland.cpp
    simplex/dual/test_costs.cpp
    simplex/dual/test_ray.cpp
    simplex/dual/test_rows.cpp
    simplex/dual/test_sides.cpp
    simplex/dual/test_solves.cpp
    simplex/dual/test_stage.cpp
    simplex/dual/test_state.cpp
    simplex/dual/test_values.cpp
    simplex/engine/test_cycles.cpp
    simplex/engine/test_events.cpp
    simplex/engine/test_faults.cpp
    simplex/engine/test_limits.cpp
    simplex/engine/test_near.cpp
    simplex/engine/test_ray.cpp
    simplex/engine/test_solve.cpp
    simplex/engine/test_window.cpp
    simplex/form/test_column.cpp
    simplex/form/test_form.cpp
    simplex/form/test_scale.cpp
    simplex/pricing/test_dse.cpp
    simplex/pricing/test_pricing.cpp
    simplex/ratio/test_ratio.cpp
    simplex/test_bricks.cpp
    simplex/test_enclosure.cpp
    simplex/utils/bases.cpp
    simplex/utils/enumeration.cpp
    simplex/utils/programs.cpp
    simplex/utils/runner.cpp
    simplex/utils/sampling.cpp)
target_include_directories(test_simplex PRIVATE simplex/utils linalg/lu/utils linalg/utils model/utils utils)
target_link_libraries(test_simplex PRIVATE biyos_internal)

biyos_add_test(test_presolve
    linalg/lu/utils/basis.cpp
    linalg/lu/utils/dense.cpp
    linalg/utils/draws.cpp
    presolve/bounds/test_derive.cpp
    presolve/bounds/test_edges.cpp
    presolve/bounds/test_side.cpp
    presolve/reduce/test_duplicate.cpp
    presolve/reduce/test_empty.cpp
    presolve/reduce/test_fixed.cpp
    presolve/reduce/test_free.cpp
    presolve/reduce/test_reduce.cpp
    presolve/reduce/test_singleton.cpp
    presolve/test_band.cpp
    presolve/test_basis.cpp
    presolve/test_duals.cpp
    presolve/test_engine.cpp
    presolve/test_matrix.cpp
    presolve/test_proof.cpp
    presolve/test_statuses.cpp
    presolve/test_unmet.cpp
    presolve/utils/candidates.cpp
    presolve/utils/conflicts.cpp
    presolve/utils/corner.cpp
    presolve/utils/draft.cpp
    presolve/utils/lines.cpp
    presolve/utils/program.cpp
    presolve/utils/registered.cpp
    presolve/utils/sides.cpp)
target_include_directories(test_presolve PRIVATE linalg/lu/utils linalg/utils presolve/utils utils)
target_link_libraries(test_presolve PRIVATE biyos_internal)

biyos_add_test(test_propagate
    propagate/test_fbbt.cpp
    propagate/test_rows.cpp
    propagate/test_sampled.cpp
    propagate/utils/fixture.cpp)
target_include_directories(test_propagate PRIVATE propagate/utils utils)
target_link_libraries(test_propagate PRIVATE biyos_internal)

biyos_add_test(test_relax
    expr/utils/curves.cpp
    expr/utils/reference.cpp
    expr/utils/sampling.cpp
    linalg/utils/entries.cpp
    relax/envelopes/test_chain.cpp
    relax/envelopes/test_extremes.cpp
    relax/envelopes/test_piecewise.cpp
    relax/envelopes/test_product.cpp
    relax/envelopes/test_quotient.cpp
    relax/envelopes/test_square.cpp
    relax/envelopes/unary/test_edges.cpp
    relax/envelopes/unary/test_tangent.cpp
    relax/envelopes/unary/test_unary.cpp
    relax/extended/test_build.cpp
    relax/extended/test_columns.cpp
    relax/extended/test_layout.cpp
    relax/extended/test_products.cpp
    relax/extended/test_relaxation.cpp
    relax/extended/test_scope.cpp
    relax/extended/test_update.cpp
    relax/test_components.cpp
    relax/test_convexity.cpp
    relax/test_prover.cpp
    relax/test_quadratic.cpp
    relax/utils/boxes.cpp
    relax/utils/builders.cpp
    relax/utils/envelopes.cpp
    relax/utils/forms.cpp
    relax/utils/quadratics.cpp
    relax/utils/samples.cpp
    relax/utils/values.cpp
    utils/exact.cpp)
target_include_directories(test_relax PRIVATE expr/utils linalg/utils relax/utils utils)
target_link_libraries(test_relax PRIVATE biyos_internal)

biyos_add_test(test_tree
    tree/test_bounds.cpp
    tree/test_domain.cpp
    tree/test_events.cpp
    tree/test_search.cpp
    tree/test_select.cpp
    tree/test_store.cpp
    tree/test_verdicts.cpp
    tree/utils/explorers.cpp
    tree/utils/fixture.cpp
    tree/utils/knapsack.cpp)
target_include_directories(test_tree PRIVATE core/utils tree/utils utils)
target_link_libraries(test_tree PRIVATE biyos_internal)

biyos_add_test(test_branch
    branch/test_fractional.cpp)
target_include_directories(test_branch PRIVATE core/utils)
target_link_libraries(test_branch PRIVATE biyos_internal)

biyos_add_test(test_capi
    capi/bricks/test_bricks.cpp
    capi/bricks/test_claim.cpp
    capi/bricks/test_factor.cpp
    capi/bricks/test_reader.cpp
    capi/bricks/test_report.cpp
    capi/bricks/test_tally.cpp
    capi/bricks/utils/script.cpp
    capi/bricks/utils/wrapped.cpp
    capi/env/events/test_events.cpp
    capi/env/events/test_format.cpp
    capi/env/events/test_spans.cpp
    capi/env/test_defaults.cpp
    capi/env/test_env.cpp
    capi/env/test_firewall.cpp
    capi/env/test_interrupt.cpp
    capi/env/test_options.cpp
    capi/env/test_threads.cpp
    capi/env/test_values.cpp
    capi/env/test_version.cpp
    capi/evaluation/mixed.cpp
    capi/evaluation/test_cache.cpp
    capi/evaluation/test_callbacks.cpp
    capi/evaluation/test_evaluation.cpp
    capi/evaluation/test_patterns.cpp
    capi/linear/test_adders.cpp
    capi/linear/test_constants.cpp
    capi/linear/test_functions.cpp
    capi/linear/test_linear.cpp
    capi/linear/test_terms.cpp
    capi/model/test_compare.cpp
    capi/model/test_copy.cpp
    capi/model/test_counts.cpp
    capi/model/test_delete.cpp
    capi/model/test_files.cpp
    capi/model/test_model.cpp
    capi/model/test_names.cpp
    capi/model/test_rebuild.cpp
    capi/model/test_start.cpp
    capi/nonlinear/test_callbacks.cpp
    capi/nonlinear/test_expressions.cpp
    capi/nonlinear/test_lists.cpp
    capi/nonlinear/test_pairs.cpp
    capi/nonlinear/test_piecewise.cpp
    capi/nonlinear/test_products.cpp
    capi/nonlinear/test_quadratic.cpp
    capi/records/test_complements.cpp
    capi/records/test_cones.cpp
    capi/records/test_constraints.cpp
    capi/records/test_indicators.cpp
    capi/records/test_objectives.cpp
    capi/records/test_ranges.cpp
    capi/records/test_special_ordered_sets.cpp
    capi/solve/test_bound.cpp
    capi/solve/test_integer.cpp
    capi/solve/test_report.cpp
    capi/solve/test_sol.cpp
    capi/solve/test_solve.cpp
    capi/utils/sample.cpp
    capi/utils/tally_table.cpp
    linalg/factor/test_factor.cpp
    linalg/factor/utils/solutions.cpp
    linalg/utils/draws.cpp
    linalg/utils/entries.cpp
    linalg/utils/systems/spectrum.cpp
    linalg/utils/systems/systems.cpp
    utils/tally.cpp)
target_include_directories(test_capi PRIVATE capi/bricks/utils capi/env/utils capi/solve/utils capi/utils io/nl/utils linalg/factor/utils linalg/utils linalg/utils/systems model/utils utils)
target_link_libraries(test_capi PRIVATE biyos::biyos biyos_internal)

add_executable(test_capi_c capi/test_header.c)
target_link_libraries(test_capi_c PRIVATE biyos::biyos)
set_target_properties(test_capi_c PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
biyos_set_warnings(test_capi_c)
add_test(NAME CApiTest.CompilesAsC99 COMMAND test_capi_c)
