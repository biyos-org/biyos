#include "core/stopping/detection/certificate.hpp"

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

Certificate::Certificate(const Lookup &lookup) : tolerances_(lookup) {}

Check Certificate::check(const Record &record) const
{
    return certificate_of(record, tolerances_);
}

}
