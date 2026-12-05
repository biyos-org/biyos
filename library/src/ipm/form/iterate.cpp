#include "ipm/form/iterate.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"

#include <vector>

namespace biyos::ipm
{

Iterate::Iterate(Counts counts, Index duals)
    : x(to_size(counts.variables)), s(to_size(counts.slacks)), lambda(to_size(counts.rows)),
      w(to_size(duals))
{
}

}
