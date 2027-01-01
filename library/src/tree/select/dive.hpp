#pragma once

#include "core/numbers.hpp"
#include "tree/domain.hpp"
#include "tree/select/select.hpp"

#include <memory>
#include <optional>
#include <vector>

namespace biyos::tree
{

class Dive final : public NodeSelector
{
  public:
    explicit Dive(std::unique_ptr<NodeSelector> fallback);

    void start(Depths depths) override;
    void open(const Entry &entry) override;
    void close(const Entry &entry) override;
    std::optional<Index> next(Real incumbent) const override;

  private:
    bool descending() const noexcept;

    std::unique_ptr<NodeSelector> fallback_;
    std::vector<Entry> children_;
    Index parent_ = -1;
    Index top_ = 0;
    Offset reach_ = 0;
};

}
