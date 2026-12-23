#include "core/stopping/limit/nodes.hpp"

#include "core/env/status.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

NodeLimit::NodeLimit(const Lookup &lookup) : limit_(lookup.get_int(Option::NodeLimit)) {}

Check NodeLimit::check(const Record &record) const
{
    if (!record.tree)
    {
        return unchecked(Kind::Limit);
    }
    return counted(record.tree->nodes, limit_, TerminationStatus::NodeLimit);
}

}
