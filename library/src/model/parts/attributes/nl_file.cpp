#include "model/model.hpp"

#include "model/parts/attributes/nl_file.hpp"

#include <utility>

namespace biyos
{

const NlFile *Model::nl_file() const noexcept
{
    return nl_file_ ? &*nl_file_ : nullptr;
}

void Model::set_nl_file(NlFile file)
{
    nl_file_ = std::move(file);
}

void Model::forget_file(std::size_t changed) noexcept
{
    if (changed > 0)
    {
        nl_file_.reset();
    }
}

}
