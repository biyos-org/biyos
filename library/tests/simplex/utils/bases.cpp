#include "bases.hpp"

namespace biyos::test
{

using basis::Status;

std::vector<Index> held(const simplex::Basis &basis)
{
    return {basis.header().begin(), basis.header().end()};
}

std::vector<Status> statuses_of(const simplex::Basis &basis)
{
    return {basis.statuses().begin(), basis.statuses().end()};
}

}
