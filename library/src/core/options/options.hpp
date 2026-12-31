#pragma once

#include "biyos/biyos.h"
#include "core/env/version.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/text/strings.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace biyos
{

class Env;

enum class Option
{
    Seed = BIYOS_OPT_SEED,
    TimeLimit = BIYOS_OPT_MAXTIME,
    Checking = BIYOS_OPT_CHK,
    Presolve = BIYOS_OPT_PRESOLVE,
    Reproducer = BIYOS_OPT_REPRO,
    FeasAbs = BIYOS_OPT_FEASTOLABS,
    FeasRel = BIYOS_OPT_FEASTOLREL,
    IntTol = BIYOS_OPT_INTTOL,
    ZeroTol = BIYOS_OPT_ZEROTOL,
    CpuTimeLimit = BIYOS_OPT_MAXCPUTIME,
    Threads = BIYOS_OPT_THREADS,
    CmpAbs = BIYOS_OPT_CMPTOLABS,
    CmpRel = BIYOS_OPT_CMPTOLREL,
    LinalgOrder = BIYOS_OPT_LAORDER,
    LinalgScale = BIYOS_OPT_LASCALE,
    ScaleRuizSweeps = BIYOS_OPT_LARUIZSWEEPS,
    ScaleRuizTol = BIYOS_OPT_LARUIZTOL,
    LinalgFactor = BIYOS_OPT_LALDL,
    PivotThresholdU = BIYOS_OPT_LAPIVTOL,
    PivotThresholdSmall = BIYOS_OPT_LAPIVZERO,
    PivotQuasidefiniteDelta = BIYOS_OPT_LAQDDELTA,
    LinalgKernel = BIYOS_OPT_LAKERNEL,
    LinalgRefine = BIYOS_OPT_LAREFINE,
    RefineTarget = BIYOS_OPT_LAREFINETOL,
    RefineRatio = BIYOS_OPT_LAREFINERATIO,
    RefineCap = BIYOS_OPT_LAREFINECAP,
    Differences = BIYOS_OPT_FD,
    FdNoise = BIYOS_OPT_FDNOISE,
    Stopping = BIYOS_OPT_STOPPING,
    StatAbs = BIYOS_OPT_STATTOLABS,
    StatRel = BIYOS_OPT_STATTOLREL,
    ComplAbs = BIYOS_OPT_COMPLTOLABS,
    ComplRel = BIYOS_OPT_COMPLTOLREL,
    IterationLimit = BIYOS_OPT_MAXITER,
    IpmKkt = BIYOS_OPT_IPMKKT,
    IpmCorrect = BIYOS_OPT_IPMCORRECT,
    IpmBarrier = BIYOS_OPT_IPMBARRIER,
    IpmStep = BIYOS_OPT_IPMSTEP,
    IpmGlobalize = BIYOS_OPT_IPMGLOBALIZE,
    IpmStart = BIYOS_OPT_IPMSTART,
    IpmHessian = BIYOS_OPT_IPMHESSIAN,
    GapAbs = BIYOS_OPT_GAPTOLABS,
    GapRel = BIYOS_OPT_GAPTOLREL,
    BarrierPower = BIYOS_OPT_IPMBARPOWER,
    BarrierLowest = BIYOS_OPT_IPMBARLOW,
    BarrierHighest = BIYOS_OPT_IPMBARHIGH,
    BarrierMode = BIYOS_OPT_IPMBARMODE,
    BarrierRatio = BIYOS_OPT_IPMBARRATIO,
    BarrierWindow = BIYOS_OPT_IPMBARWIN,
    BarrierFallback = BIYOS_OPT_IPMBARFALL,
    BarrierSafeguard = BIYOS_OPT_IPMBARGUARD,
    IpmRestore = BIYOS_OPT_IPMRESTORE,
    KktDense = BIYOS_OPT_IPMKKTDENSE,
    PresolveFixed = BIYOS_OPT_PREFIXED,
    PresolveEmpty = BIYOS_OPT_PREEMPTY,
    PresolveSingle = BIYOS_OPT_PRESINGLE,
    NodeSelect = BIYOS_OPT_NODESEL,
    TreeGapAbs = BIYOS_OPT_OPTGAPABS,
    TreeGapRel = BIYOS_OPT_OPTGAPREL,
    NodeLimit = BIYOS_OPT_MAXNODES,
    BranchRule = BIYOS_OPT_BRANCHRULE,
    IpmPairs = BIYOS_OPT_IPMPAIRS,
    PresolveDuplicate = BIYOS_OPT_PREDUP,
    PropPasses = BIYOS_OPT_PROPPASSES,
    PropTighten = BIYOS_OPT_PROPTIGHTEN,
    PresolveFree = BIYOS_OPT_PREFREE,
};

enum class OptionKind
{
    Bool = BIYOS_OPTKND_BOOL,
    Int = BIYOS_OPTKND_INT,
    Double = BIYOS_OPTKND_DBL,
    String = BIYOS_OPTKND_STR,
    Enum = BIYOS_OPTKND_ENUM,
    Flags = BIYOS_OPTKND_FLG,
};

enum class Scope
{
    Model = BIYOS_OPTSCOPE_MDL,
    Environment = BIYOS_OPTSCOPE_ENV,
};

enum class OptionSource
{
    Model = BIYOS_OPTSRC_MDL,
    Environment = BIYOS_OPTSRC_ENV,
    Default = BIYOS_OPTSRC_DFLT,
};

enum class Checking
{
    None = BIYOS_CHK_NONE,
    Cheap = BIYOS_CHK_CHEAP,
    Full = BIYOS_CHK_FULL,
};

enum class Differences
{
    Forward = BIYOS_FD_FORWARD,
    Central = BIYOS_FD_CENTRAL,
};

enum class Stopping
{
    Auto = BIYOS_STOP_AUTO,
    Kkt = BIYOS_STOP_KKT,
    Gap = BIYOS_STOP_GAP,
};

enum class BarrierMode
{
    Adaptive = BIYOS_BARMODE_ADAPTIVE,
    Free = BIYOS_BARMODE_FREE,
};

struct BoolRule
{
    bool default_value;
};

struct IntRule
{
    int default_value;
    int lower = (std::numeric_limits<int>::min)();
    int upper = (std::numeric_limits<int>::max)();
};

struct DoubleRule
{
    Real default_value;
    Real lower = -kInfinity;
    Real upper = kInfinity;
};

struct StringRule
{
    std::string_view default_value;
};

struct EnumValue
{
    int number;
    std::string_view name;
};

struct EnumRule
{
    int default_value;
    std::span<const EnumValue> values;
};

using Mask = std::uint64_t;

enum class PartDefault
{
    On,
    Off,
    Automatic,
};

enum class PartState
{
    On,
    Off,
    Default,
};

struct FlagPart
{
    Mask bit;
    std::string_view name;
    PartDefault default_value;
};

struct FlagsRule
{
    std::span<const FlagPart> parts;
};

struct Masks
{
    Mask on = 0;
    Mask off = 0;

    bool operator==(const Masks &) const = default;
};

struct Versions
{
    Version since;
    std::optional<Version> deprecated = std::nullopt;
    std::optional<Version> retired = std::nullopt;
};

struct OptionSpec
{
    Option id;
    std::string_view name;
    Scope scope{};
    std::variant<BoolRule, IntRule, DoubleRule, StringRule, EnumRule, FlagsRule> rule;
    std::string_view doc;
    Versions versions;
    std::optional<Option> replacement = std::nullopt;
};

using OptionValue = std::variant<bool, int, Real, std::string_view, Masks>;

int n_options();
Option find_option(std::string_view name);
Option find_option(int id);
std::string_view name_of(Option option);
std::string_view doc_of(Option option);
Scope scope_of(Option option);
OptionKind kind_of(Option option);
Versions versions_of(Option option);
std::optional<Option> replacement_of(Option option);
bool bool_default(Option option);
int int_default(Option option);
Real double_default(Option option);
std::string_view string_default(Option option);
const IntRule &int_rule(Option option);
const DoubleRule &double_rule(Option option);
const EnumRule &enum_rule(Option option);
std::size_t n_choices(Option option);
std::span<const FlagPart> parts_of(Option option);
Masks part_defaults(Option option);

class Options
{
  public:
    explicit Options(Env &env);
    Options(std::span<const OptionSpec> table, Env &env);

    void set_bool(Option option, bool value);
    void set_int(Option option, int value);
    void set_double(Option option, Real value);
    void set_string(Option option, std::string_view value);
    void set_flags(Option option, Masks value);
    void set(Option option, const OptionValue &value);
    void drop(Option option);
    void replace(Options &&other) noexcept;

    bool get_bool(Option option) const;
    int get_int(Option option) const;
    Real get_double(Option option) const;
    std::string_view get_string(Option option) const;
    Masks get_flags(Option option) const;

    const OptionValue &value_of(Option option) const;
    OptionSource source_of(Option option) const;
    std::span<const OptionSpec> table() const noexcept;

    template <typename E>
        requires std::is_enum_v<E>
    E get_enum(Option option) const
    {
        return static_cast<E>(enum_value(option));
    }

  private:
    std::vector<OptionValue> defaults();

    int enum_value(Option option) const;

    std::span<const OptionSpec> table_;
    Env &env_;
    Strings strings_;
    std::vector<OptionValue> values_;
    std::vector<OptionSource> sources_;
};

}
