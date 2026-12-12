#include "model/model.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "model/parts/attributes/starts.hpp"
#include "model/utils/checks.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <string_view>

namespace biyos
{

namespace
{

constexpr std::string_view kStart = "start";
constexpr std::string_view kMultiplierStart = "multiplier start";
constexpr std::array kStarted{Family::Variable};
constexpr std::array kMultiplied{Family::Variable, Family::Constraint};

void check_family(std::span<const Family> holders, Family family, std::string_view what)
{
    if (std::ranges::find(holders, family) == holders.end())
    {
        const std::string where = "family '" + std::string(noun_of(family)) + "'";
        throw Error(ErrorKind::InvalidArgument, where, "holds no " + std::string(what));
    }
}

}

Real Model::start_of(Family family, Index index) const
{
    check_index(noun_of(family), index, n_of(family));
    return starts_[slot(family)].at(index);
}

void Model::set_starts(Family family, std::span<const Index> indices, std::span<const Real> values)
{
    check_family(kStarted, family, kStart);
    starts_[slot(family)].set(noun_of(family), kStart, n_of(family), indices, values);
}

void Model::delete_starts(Family family, std::span<const Index> indices)
{
    starts_[slot(family)].remove(noun_of(family), n_of(family), indices);
}

void Model::renumber_starts(Family family, std::span<const Index> map) noexcept
{
    starts_[slot(family)].renumber(map);
}

Real Model::multiplier_start_of(Family family, Index index) const
{
    check_index(noun_of(family), index, n_of(family));
    return multiplier_starts_[slot(family)].at(index);
}

void Model::set_multiplier_starts(Family family,
                                  std::span<const Index> indices,
                                  std::span<const Real> values)
{
    check_family(kMultiplied, family, kMultiplierStart);
    RecordStarts &starts = multiplier_starts_[slot(family)];
    starts.set(noun_of(family), kMultiplierStart, n_of(family), indices, values);
}

void Model::delete_multiplier_starts(Family family, std::span<const Index> indices)
{
    multiplier_starts_[slot(family)].remove(noun_of(family), n_of(family), indices);
}

void Model::renumber_multiplier_starts(Family family, std::span<const Index> map) noexcept
{
    multiplier_starts_[slot(family)].renumber(map);
}

}
