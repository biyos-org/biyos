#include "conflicts.hpp"

#include "core/numeric/limits.hpp"
#include "expr/forms/terms.hpp"
#include "lines.hpp"
#include "model/model.hpp"

#include <array>

namespace biyos::test
{

Model fixed_sum()
{
    const std::array columns{column(1.0, 1.0), column(2.0, 2.0)};
    const std::array lines{row({term(0, 1.0), term(1, 1.0)}, 4.0, 4.0)};
    return model_of(columns, lines);
}

Model past_bound()
{
    const std::array columns{column(0.0, 1.0), column(1.0, 1.0)};
    const std::array lines{row({term(0, 1.0), term(1, 1.0)}, 5.0, kInfinity)};
    return model_of(columns, lines);
}

Model two_singletons()
{
    const std::array columns{column(0.0, 10.0)};
    const std::array lines{row({term(0, 1.0)}, 6.0, kInfinity),
                           row({term(0, 2.0)}, -kInfinity, 6.0)};
    return model_of(columns, lines);
}

Model crossed_sides()
{
    const std::array columns{column(-kInfinity, kInfinity)};
    const std::array lines{row({term(0, 1.0)}, 2.0, 1.0)};
    return model_of(columns, lines);
}

Model pinned_empty()
{
    const std::array columns{column(-1.0, 1.0)};
    const std::array lines{row({term(0, 0.001)}, 0.0, 0.0), row({term(0, 1.0)}, 5e-6, kInfinity)};
    return model_of(columns, lines);
}

Model pinned_singleton()
{
    const std::array columns{column(-1.0, 1.0), column(-1.0, 0.0)};
    const std::array lines{row({term(0, 0.001)}, 0.0, 0.0),
                           row({term(0, 1.0), term(1, 1.0)}, 5e-6, kInfinity)};
    return model_of(columns, lines);
}

Model pinned_opposite()
{
    const std::array columns{column(-1.0, 1.0), column(0.0, 10.0)};
    const std::array lines{row({term(0, 0.001)}, 0.0, 0.0),
                           row({term(0, 1.0), term(1, 1.0)}, -kInfinity, 2e-6),
                           row({term(1, 1.0)}, 6e-6, kInfinity)};
    return model_of(columns, lines);
}

Model lower_pin()
{
    const std::array columns{column(-1.0, 1.0)};
    const std::array lines{row({term(0, 1.0)}, 1.0, kInfinity),
                           row({term(0, 1.0)}, -kInfinity, 0.0)};
    return model_of(columns, lines);
}

Model upper_pin()
{
    const std::array columns{column(-1.0, 1.0)};
    const std::array lines{row({term(0, 1.0)}, -kInfinity, -1.0),
                           row({term(0, 1.0)}, 0.0, kInfinity)};
    return model_of(columns, lines);
}

Model parallel()
{
    const std::array columns{column(-5.0, 5.0), column(-5.0, 5.0)};
    const std::array lines{row({term(0, 1.0), term(1, 1.0)}, 1.0, kInfinity),
                           row({term(0, 1.0), term(1, 1.0 + 0x1p-51)}, -kInfinity, 0.5)};
    return model_of(columns, lines);
}

}
