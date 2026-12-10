#include "models.hpp"

#include "errors.hpp"

namespace biyos::cli
{

Model read_model(BIYOS_env *env, const std::string &path, BIYOS_int format)
{
    BIYOS_model *raw_model = nullptr;
    ensure(BIYOS_readmdl(env, path.c_str(), format, &raw_model));
    return Model(raw_model);
}

}
