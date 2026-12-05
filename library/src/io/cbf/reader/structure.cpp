#include "io/cbf/reader/structure.hpp"

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "core/text/text.hpp"
#include "io/cbf/domains.hpp"
#include "io/cbf/reader/body.hpp"
#include "io/cbf/reader/instance.hpp"
#include "io/utils/records.hpp"
#include "io/utils/report.hpp"
#include "model/model.hpp"

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace biyos::cbf
{

namespace
{

constexpr Offset kNewest = 3;

struct Header
{
    Index total;
    Index count;
};

Header header_of(Body &body)
{
    const Fields fields = body.next(2);
    return Header{.total = body.count(fields[0]), .count = body.count(fields[1])};
}

Index size_of(const Body &body, std::string_view field, Index left, std::string_view noun)
{
    const Index size = body.count(field);
    if (size == 0)
    {
        bad_file(body.lines(), "a cone holds no " + std::string(noun));
    }
    if (size > left)
    {
        bad_file(body.lines(),
                 "the cones hold more " + std::string(noun) + "s than the header says");
    }
    return size;
}

void check_left(const Body &body, const Header &header, Index left, std::string_view noun)
{
    if (left > 0)
    {
        const std::string held = text_of(header.total - left) + " " + std::string(noun) + "s";
        bad_file(body.lines(), "the cones hold " + held + ", not " + text_of(header.total));
    }
}

void check_table(const Body &body, const Conic &conic, const Instance &instance)
{
    const bool dual = conic.kind == ConeKind::DualPower;
    const auto &tables = dual ? instance.duals : instance.powers;
    if (conic.table != kNoTable && to_size(conic.table) >= tables.size())
    {
        const std::string keyword = dual ? "POW*CONES" : "POWCONES";
        bad_file(body.lines(), "cone table " + text_of(conic.table) + " is not in " + keyword);
    }
}

Domain domain_in(const Body &body, std::string_view word, const Instance &instance)
{
    const std::optional<Domain> domain = domain_of(word);
    if (!domain)
    {
        bad_file(body.lines(), "unknown cone " + quote(word));
    }
    if (const Conic *conic = std::get_if<Conic>(&*domain))
    {
        check_table(body, *conic, instance);
    }
    return *domain;
}

std::vector<Block> blocks_of(Body &body, const Instance &instance, Index &total)
{
    const Header header = header_of(body);
    std::vector<Block> blocks;
    Index left = header.total;
    for (Index k = 0; k < header.count; ++k)
    {
        const Fields fields = body.next(2);
        const Domain domain = domain_in(body, fields[0], instance);
        const Index size = size_of(body, fields[1], left, "member");
        blocks.push_back(Block{.domain = domain, .size = size, .line = body.lines().number()});
        left -= size;
    }
    check_left(body, header, left, "member");
    total = header.total;
    return blocks;
}

Variable variable_of(const Domain &domain) noexcept
{
    const Linear *linear = std::get_if<Linear>(&domain);
    const Linear bounds = linear != nullptr ? *linear : Linear::Free;
    return Variable{
        .kind = VariableKind::Continuous,
        .lower = lower_of(bounds),
        .upper = upper_of(bounds),
    };
}

Real parameter_of(Body &body)
{
    const Fields fields = body.next(1);
    const Real value = body.value(fields[0]);
    if (std::signbit(value) || is_zero(value))
    {
        bad_file(body.lines(), "parameter " + text_of(value) + " is not positive");
    }
    return value;
}

}

void read_version(Body &body)
{
    const Fields fields = body.next(1);
    const Offset version = body.integer(fields[0]);
    if (version < 1)
    {
        bad_file(body.lines(), "version " + text_of(version) + " is below 1");
    }
    if (version > kNewest)
    {
        unsupported(body.lines(), "version " + text_of(version) + " is newer than 3");
    }
}

void read_tables(Body &body, std::vector<std::vector<Real>> &tables)
{
    const Fields fields = body.next(2);
    const Header header{.total = body.count(fields[1]), .count = body.count(fields[0])};
    Index left = header.total;
    for (Index k = 0; k < header.count; ++k)
    {
        const Index size = size_of(body, body.next(1)[0], left, "parameter");
        std::vector<Real> &table = tables.emplace_back();
        for (Index j = 0; j < size; ++j)
        {
            table.push_back(parameter_of(body));
        }
        left -= size;
    }
    check_left(body, header, left, "parameter");
}

ObjectiveSense read_sense(Body &body)
{
    const std::string_view word = body.next(1)[0];
    if (word == "MIN")
    {
        return ObjectiveSense::Minimize;
    }
    if (word != "MAX")
    {
        bad_file(body.lines(), quote(word) + " is not MIN or MAX");
    }
    return ObjectiveSense::Maximize;
}

void read_variables(Body &body, Instance &instance)
{
    Index total = 0;
    instance.columns = blocks_of(body, instance, total);
    instance.variables.reserve(to_size(total));
    for (const Block &block : instance.columns)
    {
        instance.variables.insert(instance.variables.end(),
                                  to_size(block.size),
                                  variable_of(block.domain));
    }
}

void read_integers(Body &body, Instance &instance)
{
    const Index count = body.count(body.next(1)[0]);
    const auto n = to_index(instance.variables.size());
    for (Index k = 0; k < count; ++k)
    {
        const Index j = body.index(body.next(1)[0], n, "variable");
        Variable &variable = instance.variables[to_size(j)];
        if (variable.kind == VariableKind::Integer)
        {
            bad_file(body.lines(), "variable " + text_of(j) + " is listed twice");
        }
        variable.kind = VariableKind::Integer;
    }
}

void read_constraints(Body &body, Instance &instance)
{
    Index total = 0;
    instance.rows = blocks_of(body, instance, total);
    instance.constants.assign(to_size(total), 0.0);
}

}
