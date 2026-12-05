#pragma once

#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

class Feasibility final : public StoppingTest
{
  public:
    explicit Feasibility(const Lookup &lookup);

    Check check(const Record &record) const override;

  private:
    struct Pick
    {
        const Entry *entry = nullptr;
        bool failed = false;
        Real violation = 0.0;
    };

    Pick pick(const Record &record) const noexcept;
    Pick judged(const Entry &entry) const noexcept;
    Check reported(const Pick &pick) const noexcept;

    Tolerances tolerances_;
};

}
