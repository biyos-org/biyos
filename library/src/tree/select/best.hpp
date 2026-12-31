#pragma once

#include "core/numbers.hpp"
#include "tree/domain.hpp"
#include "tree/select/select.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace biyos::tree
{

class Best final : public NodeSelector
{
  public:
    void start(Depths depths) override;
    void open(const Entry &entry) override;
    void close(const Entry &entry) override;
    std::optional<Index> next(Real incumbent) const override;

  private:
    std::size_t position_of(const Entry &entry) const;
    void place(std::size_t at, const Entry &entry);
    void rise(std::size_t at);
    void sink(std::size_t at);

    std::vector<Entry> heap_;
    std::vector<Index> positions_;
};

}
