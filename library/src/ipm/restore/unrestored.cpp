#include "ipm/restore/unrestored.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/restore/restore.hpp"

#include <span>

namespace biyos::ipm
{

Problem *Unrestored::do_prepare(Form &, Timing)
{
    return nullptr;
}

Real Unrestored::do_start(const Entry &entry, Iterate &)
{
    return entry.mu;
}

void Unrestored::do_recover(const Iterate &, std::span<Real>, std::span<Real>, Timing) {}

void Unrestored::do_multipliers(const Iterate &, Iterate &) {}

}
