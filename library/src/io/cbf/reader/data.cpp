#include "io/cbf/reader/data.hpp"

#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/reader/body.hpp"
#include "io/cbf/reader/instance.hpp"
#include "io/utils/records.hpp"
#include "io/utils/report.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::cbf
{

namespace
{

void mark(const Body &body, std::vector<bool> &given, Index index, std::string_view noun)
{
    if (given[to_size(index)])
    {
        bad_file(body.lines(),
                 "repeats the coefficient of " + std::string(noun) + " " + text_of(index));
    }
    given[to_size(index)] = true;
}

}

void read_objective_terms(Body &body, Instance &instance)
{
    const Index count = body.count(body.next(1)[0]);
    const auto n = to_index(instance.variables.size());
    std::vector<bool> given(instance.variables.size(), false);
    for (Index k = 0; k < count; ++k)
    {
        const Fields fields = body.next(2);
        const Index j = body.index(fields[0], n, "variable");
        mark(body, given, j, "variable");
        instance.objective.push_back(
            LinearTerm{.variable = j, .coefficient = body.value(fields[1])});
    }
}

void read_objective_constant(Body &body, Instance &instance)
{
    instance.constant = body.value(body.next(1)[0]);
}

void read_terms(Body &body, Instance &instance)
{
    const Index count = body.count(body.next(1)[0]);
    const auto m = to_index(instance.constants.size());
    const auto n = to_index(instance.variables.size());
    for (Index k = 0; k < count; ++k)
    {
        const Fields fields = body.next(3);
        instance.entries.push_back(Entry{
            .row = body.index(fields[0], m, "row"),
            .column = body.index(fields[1], n, "variable"),
            .value = body.value(fields[2]),
            .line = body.lines().number(),
        });
    }
}

void read_constants(Body &body, Instance &instance)
{
    const Index count = body.count(body.next(1)[0]);
    const auto m = to_index(instance.constants.size());
    std::vector<bool> given(instance.constants.size(), false);
    for (Index k = 0; k < count; ++k)
    {
        const Fields fields = body.next(2);
        const Index i = body.index(fields[0], m, "row");
        mark(body, given, i, "row");
        instance.constants[to_size(i)] = body.value(fields[1]);
    }
}

}
