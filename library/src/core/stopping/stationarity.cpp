#include "core/stopping/stationarity.hpp"

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

Stationarity::Stationarity(const Lookup &lookup) : tolerances_(lookup) {}

Check Stationarity::check(const Record &record) const
{
    return stationarity_of(record, tolerances_);
}

LinearStationarity::LinearStationarity(const Lookup &lookup) : tolerances_(lookup) {}

Check LinearStationarity::check(const Record &record) const
{
    return linear_stationarity_of(record, tolerances_);
}

}
