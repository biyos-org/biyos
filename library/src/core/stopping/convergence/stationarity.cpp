#include "core/stopping/convergence/stationarity.hpp"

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

RestorationStationarity::RestorationStationarity(const Lookup &lookup) : tolerances_(lookup) {}

Check RestorationStationarity::check(const Record &record) const
{
    return restoration_stationarity_of(record, tolerances_);
}

GapStationarity::GapStationarity(const Lookup &lookup) : tolerances_(lookup) {}

Check GapStationarity::check(const Record &record) const
{
    return gap_stationarity_of(record, tolerances_);
}

}
