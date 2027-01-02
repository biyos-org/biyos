#include "core/options/table.hpp"

#include "core/env/error.hpp"
#include "core/env/version.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/checks.hpp"
#include "core/text/text.hpp"

#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace biyos
{

namespace
{
constexpr Version kProject{BIYOS_VERSION_MAJOR, BIYOS_VERSION_MINOR, BIYOS_VERSION_PATCH};

constexpr Real kBelowHalf = 0.49999999999999994;
constexpr Real kBelowOne = 0.9999999999999999;
constexpr Real kPivotZero = 2.220446049250313e-14;

constexpr std::array kChecking{
    EnumValue{.number = BIYOS_CHK_NONE, .name = "none"},
    EnumValue{.number = BIYOS_CHK_CHEAP, .name = "cheap"},
    EnumValue{.number = BIYOS_CHK_FULL, .name = "full"},
};
static_assert(kChecking.size() == static_cast<std::size_t>(Checking::Full));

constexpr std::array kDifferences{
    EnumValue{.number = BIYOS_FD_FORWARD, .name = "forward"},
    EnumValue{.number = BIYOS_FD_CENTRAL, .name = "central"},
};
static_assert(kDifferences.size() == static_cast<std::size_t>(Differences::Central));

constexpr std::array kStopping{
    EnumValue{.number = BIYOS_STOP_AUTO, .name = "auto"},
    EnumValue{.number = BIYOS_STOP_KKT, .name = "kkt"},
    EnumValue{.number = BIYOS_STOP_GAP, .name = "gap"},
};
static_assert(kStopping.size() == static_cast<std::size_t>(Stopping::Gap));

constexpr std::array kBarrierModes{
    EnumValue{.number = BIYOS_BARMODE_ADAPTIVE, .name = "adaptive"},
    EnumValue{.number = BIYOS_BARMODE_FREE, .name = "free"},
};
static_assert(kBarrierModes.size() == static_cast<std::size_t>(BarrierMode::Free));

constexpr std::array kTable{
    OptionSpec{
        .id = Option::Seed,
        .name = "seed",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = 0, .lower = 0},
        .doc = "Seed of every random choice.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::TimeLimit,
        .name = "maxtime",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = kInfinity, .lower = 0.0},
        .doc = "Wall time limit in seconds.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::Checking,
        .name = "checking",
        .scope = Scope::Model,
        .rule = EnumRule{.default_value = BIYOS_CHK_CHEAP, .values = kChecking},
        .doc = "Invariant checks to run.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::Presolve,
        .name = "presolve",
        .scope = Scope::Model,
        .rule = BoolRule{.default_value = true},
        .doc = "Simplify the model before solving it.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::Reproducer,
        .name = "repro",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = ""},
        .doc = "File the solve writes its model, options, seed and version to. Empty for none.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::FeasAbs,
        .name = "feastol_abs",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-6, .lower = 0.0},
        .doc = "Absolute tolerance of a bound or an equality.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::FeasRel,
        .name = "feastol_rel",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-6, .lower = 0.0},
        .doc = "Relative tolerance of a bound or an equality.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IntTol,
        .name = "inttol",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-5, .lower = 0.0, .upper = kBelowHalf},
        .doc = "Largest distance to the nearest integer of a value taken as integral.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::ZeroTol,
        .name = "zerotol",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-9, .lower = 0.0},
        .doc = "Largest magnitude of a value taken as zero.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::CpuTimeLimit,
        .name = "maxcputime",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = kInfinity, .lower = 0.0},
        .doc = "CPU time limit in seconds, counting the thread that makes the call.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::Threads,
        .name = "threads",
        .scope = Scope::Environment,
        .rule = IntRule{.default_value = 1, .lower = 1},
        .doc = "Threads that evaluate the model and factor linear systems, at most the hardware "
               "threads. Results are the same for every count.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::CmpAbs,
        .name = "cmptol_abs",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-6, .lower = 0.0},
        .doc = "Absolute tolerance of a comparison in an expression.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::CmpRel,
        .name = "cmptol_rel",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-6, .lower = 0.0},
        .doc = "Relative tolerance of a comparison in an expression.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::LinalgOrder,
        .name = "la_order",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "amd"},
        .doc = "The fill-reducing ordering of a sparse factor: natural, amd or matched.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::LinalgScale,
        .name = "la_scale",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "ruiz"},
        .doc = "The scaling of a factored matrix: none or ruiz.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::ScaleRuizSweeps,
        .name = "la_ruizsweeps",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = 20, .lower = 1},
        .doc = "Largest number of sweeps of the ruiz scaling.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::ScaleRuizTol,
        .name = "la_ruiztol",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-2, .lower = 0.0},
        .doc = "Largest distance from 1 of a row's infinity norm at which the ruiz scaling stops.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::LinalgFactor,
        .name = "la_ldl",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "multifrontal"},
        .doc = "The solver that factors a symmetric system of a method or of a curvature proof: "
               "lapack or multifrontal.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PivotThresholdU,
        .name = "la_pivtol",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-2, .lower = kTiniest, .upper = 0.5},
        .doc =
            "Threshold u of the threshold pivoting: every entry of L is at most 1/u in size. "
            "Where that delays many pivots, an interior point method that refines its solves also "
            "takes smaller ones, as long as a check finds the factor accurate.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PivotThresholdSmall,
        .name = "la_pivzero",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = kPivotZero, .lower = 0.0, .upper = 1.0},
        .doc = "Size, relative to the largest entry of its column in the scaled matrix, at or "
               "below which a pivot is zero.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PivotQuasidefiniteDelta,
        .name = "la_qddelta",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-8, .lower = kTiniest, .upper = kLargest},
        .doc = "Size the quasidefinite pivoting gives a pivot too small or of the wrong sign.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::LinalgKernel,
        .name = "la_kernel",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "native"},
        .doc = "The dense kernels a native factor runs on: native or blas.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::LinalgRefine,
        .name = "la_refine",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "classic"},
        .doc = "The refinement of a solve: none or classic. In a step of the interior point method "
               "whose constraints are regularised, classic goes on with GMRES.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::RefineTarget,
        .name = "la_refinetol",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = kEpsilon, .lower = 0.0},
        .doc = "Backward error at which the refinement of a solve stops.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::RefineRatio,
        .name = "la_refineratio",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 0.5, .lower = 0.0, .upper = 1.0},
        .doc = "Largest ratio of successive backward errors that keeps classic refinement going.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::RefineCap,
        .name = "la_refinecap",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = 10, .lower = 0},
        .doc = "Largest number of steps of the refinement of a solve. An interior point method "
               "reserves two vectors a step, for at most 30 steps.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::Differences,
        .name = "fd",
        .scope = Scope::Model,
        .rule = EnumRule{.default_value = BIYOS_FD_FORWARD, .values = kDifferences},
        .doc = "The finite differences that fill a callback's missing derivatives.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::FdNoise,
        .name = "fd_noise",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = kEpsilon, .lower = kEpsilon, .upper = kBelowOne},
        .doc = "Relative error of a function's values, which sets the steps of finite differences "
               "and the changes the interior point line search treats as rounding.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::Stopping,
        .name = "stopping",
        .scope = Scope::Model,
        .rule = EnumRule{.default_value = BIYOS_STOP_AUTO, .values = kStopping},
        .doc = "The tests that decide when a solve, or a node of a tree search, stops; auto picks "
               "gap for an LP whose variables are all continuous and kkt otherwise. On any other "
               "model whose variables are all continuous, it goes on once the kkt tests pass "
               "until the gap closes, for at most as many iterations again. A preset sets the "
               "defaults of the tolerances it reads.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::StatAbs,
        .name = "stattol_abs",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-3, .lower = 0.0},
        .doc = "Absolute tolerance of the stationarity test.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::StatRel,
        .name = "stattol_rel",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-6, .lower = 0.0},
        .doc = "Relative tolerance of the stationarity test.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::ComplAbs,
        .name = "compltol_abs",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-3, .lower = 0.0},
        .doc = "Absolute tolerance of the complementarity test.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::ComplRel,
        .name = "compltol_rel",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-6, .lower = 0.0},
        .doc = "Relative tolerance of the complementarity test.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IterationLimit,
        .name = "maxiter",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = 3000, .lower = 0},
        .doc = "Iteration limit of a solve, or of each node of a tree search.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmKkt,
        .name = "ipm_kkt",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "augmented"},
        .doc = "The Newton system an interior point method solves: augmented, normal, or auto. "
               "On a model whose Hessian has no entry, such as a linear one, auto compares the "
               "work of an iteration under both and takes the smaller. On any other model it "
               "takes augmented. A debug message names the system taken and, after a comparison, "
               "gives both works in its fields normal and augmented. The comparison stops once "
               "normal is past augmented, and normal is then a lower bound. Under normal, a "
               "linear solver that does not count its pivots cannot see a negative pivot.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmCorrect,
        .name = "ipm_correct",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "inertia"},
        .doc = "The regularisation of the interior point Newton system: fixed or inertia. Under "
               "normal, fixed raises its primal shift when a factor fails.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmBarrier,
        .name = "ipm_barrier",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "monotone"},
        .doc = "The barrier parameter update of an interior point method: monotone, probing, "
               "quality or centrality.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmStep,
        .name = "ipm_step",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "boundary"},
        .doc = "The step length rule of an interior point method: boundary.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmGlobalize,
        .name = "ipm_globalize",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "filter"},
        .doc = "The globalization of an interior point method: filter or none.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmStart,
        .name = "ipm_start",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "push"},
        .doc = "The starting point of an interior point method: push or lsq. Both push the point "
               "inside its bounds. Under lsq, the row multipliers start at their least-squares "
               "estimate, or at zero when that estimate fails or is too large.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmHessian,
        .name = "ipm_hessian",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "exact"},
        .doc = "The Hessian of an interior point method: exact.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::GapAbs,
        .name = "gaptol_abs",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = kInfinity, .lower = 0.0},
        .doc = "Absolute tolerance of the gap test.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::GapRel,
        .name = "gaptol_rel",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-8, .lower = 0.0},
        .doc = "Relative tolerance of the gap test.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BarrierPower,
        .name = "ipm_bar_power",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 3.0, .lower = 0.0},
        .doc = "Exponent of the probing rule, applied to the ratio of the complementarity after an "
               "affine step to the current one.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BarrierLowest,
        .name = "ipm_bar_low",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-6, .lower = 0.0, .upper = 1.0},
        .doc = "Smallest multiple of the average complementarity an adaptive barrier rule may set.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BarrierHighest,
        .name = "ipm_bar_high",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1000.0, .lower = 1.0},
        .doc = "Largest multiple of the average complementarity an adaptive barrier rule may set.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BarrierMode,
        .name = "ipm_bar_mode",
        .scope = Scope::Model,
        .rule = EnumRule{.default_value = BIYOS_BARMODE_ADAPTIVE, .values = kBarrierModes},
        .doc = "Whether an adaptive barrier rule falls back to a monotone decrease when the KKT "
               "error grows.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BarrierRatio,
        .name = "ipm_bar_ratio",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 0.9999, .lower = 0.0, .upper = kBelowOne},
        .doc = "Fraction of the largest recent KKT error a point must not exceed to keep an "
               "adaptive barrier rule free.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BarrierWindow,
        .name = "ipm_bar_win",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = 5, .lower = 0, .upper = 1000},
        .doc = "Number of past points whose KKT errors an adaptive barrier rule compares against, "
               "besides the last.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BarrierFallback,
        .name = "ipm_bar_fall",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 0.8, .lower = 0.0, .upper = 1.0},
        .doc = "Fraction of the average complementarity at which a monotone decrease starts.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BarrierSafeguard,
        .name = "ipm_bar_guard",
        .scope = Scope::Model,
        .rule = BoolRule{.default_value = false},
        .doc = "Whether the probing rule raises its multiple when the affine step loses "
               "complementarity.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmRestore,
        .name = "ipm_restore",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "feasibility"},
        .doc = "The feasibility restoration of an interior point method: feasibility or none.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::KktDense,
        .name = "ipm_kkt_dense",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = -1, .lower = -1},
        .doc = "Under normal, the number of nonzeros past which a column of the Jacobian is dense "
               "and kept out of the product. -1 takes floor(10 sqrt(m)), m the number of rows of "
               "the Jacobian.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PresolveFixed,
        .name = "pre_fixed",
        .scope = Scope::Model,
        .rule = BoolRule{.default_value = true},
        .doc = "Let presolve substitute a variable whose bounds match bit for bit, so 0.0 and "
               "-0.0 differ, into its constraints, so that pre_empty can remove one left with no "
               "variable. Such a variable is held at its value whatever this option.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PresolveEmpty,
        .name = "pre_empty",
        .scope = Scope::Model,
        .rule = BoolRule{.default_value = true},
        .doc = "Let presolve remove a linear constraint with no variable left, after checking its "
               "constant against its bounds.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PresolveSingle,
        .name = "pre_single",
        .scope = Scope::Model,
        .rule = BoolRule{.default_value = true},
        .doc = "Let presolve turn a linear constraint with one variable left into bounds on that "
               "variable.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::NodeSelect,
        .name = "nodesel",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "dive"},
        .doc = "The rule a tree search uses to pick the next open node: best or dive.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::TreeGapAbs,
        .name = "optgap_abs",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-6, .lower = 0.0},
        .doc = "Absolute tolerance of a tree search, on the gap between its incumbent and its "
               "bound and on the one between its incumbent and the point it returns. The gap "
               "test of a solve has gaptol_abs instead.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::TreeGapRel,
        .name = "optgap_rel",
        .scope = Scope::Model,
        .rule = DoubleRule{.default_value = 1e-4, .lower = 0.0},
        .doc = "Relative tolerance of a tree search, on the gap between its incumbent and its "
               "bound and on the one between its incumbent and the point it returns. The gap "
               "test of a solve has gaptol_rel instead.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::NodeLimit,
        .name = "maxnodes",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = (std::numeric_limits<int>::max)(), .lower = 0},
        .doc = "Limit on the nodes a tree search solves. The largest value sets no limit.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::BranchRule,
        .name = "branchrule",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "fractional"},
        .doc = "The rule a tree search uses to split a node into children: fractional.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::IpmPairs,
        .name = "ipm_pairs",
        .scope = Scope::Model,
        .rule = StringRule{.default_value = "penalty"},
        .doc = "The treatment of complementarity pairs in an interior point method: penalty.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PresolveDuplicate,
        .name = "pre_dup",
        .scope = Scope::Model,
        .rule = BoolRule{.default_value = true},
        .doc = "Let presolve merge a linear constraint that is a multiple of another into the "
               "bounds of the other.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PropPasses,
        .name = "prop_passes",
        .scope = Scope::Model,
        .rule = IntRule{.default_value = 8, .lower = 1},
        .doc = "Largest number of passes of bound propagation. A cost choice: the first pass walks "
               "every row with a finite bound, a later one those whose variables moved, and some "
               "models tighten a little at every pass without end.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PropTighten,
        .name = "prop_tighten",
        .scope = Scope::Model,
        .rule = BoolRule{.default_value = true},
        .doc = "Let a solve run bound propagation before presolve and end the solve when it proves "
               "the model infeasible.",
        .versions = {.since = {0, 1, 0}},
    },
    OptionSpec{
        .id = Option::PresolveFree,
        .name = "pre_free",
        .scope = Scope::Model,
        .rule = BoolRule{.default_value = true},
        .doc = "Let presolve drop a constraint whose two bounds are infinite.",
        .versions = {.since = {0, 1, 0}},
    },
};

static_assert(well_formed(kTable, kProject));
static_assert(kTable.size() == static_cast<std::size_t>(Option::PresolveFree));

}

std::span<const OptionSpec> option_table()
{
    return kTable;
}

std::size_t index_of(Option option)
{
    return static_cast<std::size_t>(option) - 1;
}

const OptionSpec &row_of(std::span<const OptionSpec> table, Option option)
{
    const std::size_t index = index_of(option);
    if (index >= table.size())
    {
        const std::string id = text_of(static_cast<int>(option));
        throw Error(ErrorKind::Internal, "option " + id, "has no table row");
    }
    return table[index];
}

}
