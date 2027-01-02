#include "chain.hpp"

#include "core/numbers.hpp"
#include "coupling.hpp"
#include "entries.hpp"
#include "linalg/sparse/matrix.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace biyos::test
{

linalg::Matrix chained(const Chain &chain)
{
    const Index strong = (chain.stages - 1) * chain.width;
    const Index size = (chain.stages + 1) * chain.width;
    const Real held = 4.0 * chain.width;
    std::vector<Entry> entries;
    for (Index row = 0; row < size; ++row)
    {
        const bool weak = row < strong;
        entries.push_back({row, row, weak ? chain.pivot : held});
        for (Index column = (std::max)(Index{0}, row - chain.width); column < row; ++column)
        {
            const bool same = row / chain.width == column / chain.width;
            entries.push_back({row, column, weak && same ? 0.0 : coupling(row, column)});
        }
    }
    return assemble(size, std::move(entries));
}

}
