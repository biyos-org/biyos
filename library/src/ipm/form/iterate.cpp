#include "ipm/form/iterate.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"

#include <vector>

namespace biyos::ipm
{

Iterate::Iterate(Counts counts)
    : x(to_size(counts.variables)), s(to_size(counts.slacks)), lambda(to_size(counts.rows)),
      zl(to_size(counts.variables)), zu(to_size(counts.variables)), vl(to_size(counts.slacks)),
      vu(to_size(counts.slacks))
{
}

}
