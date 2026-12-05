#include "biyos/biyos.h"
#include "handles.hpp"

#include <gtest/gtest.h>

#include <latch>
#include <string>
#include <thread>

using biyos::test::Env;
using biyos::test::last_error;
using biyos::test::last_message;
using biyos::test::Model;

namespace
{

int analyse(BIYOS_index,
            const BIYOS_offset *,
            const BIYOS_index *,
            const BIYOS_int *,
            const BIYOS_index *,
            const BIYOS_index *,
            const BIYOS_real *,
            void *)
{
    return 0;
}

int factor(const BIYOS_real *, BIYOS_ldlrep *, void *)
{
    return 0;
}

int solve(BIYOS_index, BIYOS_real *, void *)
{
    return 0;
}

void fail_read(BIYOS_env *env, BIYOS_int id, std::latch &failed, std::string &seen)
{
    BIYOS_int value = 0;
    EXPECT_EQ(BIYOS_getenvintopt(env, id, &value), BIYOS_ERR_BADARG);
    failed.arrive_and_wait();
    seen = last_message(env);
}

}

TEST(CApiTest, Create)
{
    BIYOS_env *env = nullptr;
    ASSERT_EQ(BIYOS_newenv(&env), BIYOS_OK);
    EXPECT_NE(env, nullptr);
    EXPECT_STREQ(last_message(env), "");
    EXPECT_EQ(BIYOS_freeenv(env), BIYOS_OK);
}

TEST(CApiTest, NullCreate)
{
    EXPECT_EQ(BIYOS_newenv(nullptr), BIYOS_ERR_BADARG);
}

TEST(CApiTest, NullFree)
{
    EXPECT_EQ(BIYOS_freeenv(nullptr), BIYOS_OK);
}

TEST(CApiTest, NoError)
{
    const Env env;
    const BIYOS_error error = last_error(env.get());
    EXPECT_EQ(error.status, BIYOS_OK);
    EXPECT_EQ(error.mdl, nullptr);
    EXPECT_STREQ(error.msg, "");
}

TEST(CApiTest, ErrorModel)
{
    const Env env;
    const Model model(env);
    EXPECT_EQ(BIYOS_getnvar(model.get(), nullptr), BIYOS_ERR_BADARG);
    const BIYOS_error error = last_error(env.get());
    EXPECT_EQ(error.status, BIYOS_ERR_BADARG);
    EXPECT_EQ(error.mdl, model.get());
    EXPECT_EQ(BIYOS_setenvintopt(env.get(), BIYOS_OPT_SEED, -1), BIYOS_ERR_BADARG);
    EXPECT_EQ(last_error(env.get()).mdl, nullptr);
}

TEST(CApiTest, ErrorThreads)
{
    const Env env;
    std::latch failed(2);
    std::string first;
    std::string second;
    std::thread one(fail_read, env.get(), 998, std::ref(failed), std::ref(first));
    std::thread two(fail_read, env.get(), 999, std::ref(failed), std::ref(second));
    one.join();
    two.join();
    EXPECT_NE(first.find("998"), std::string::npos);
    EXPECT_NE(second.find("999"), std::string::npos);
    EXPECT_STREQ(env.message().c_str(), "");
}

TEST(CApiTest, ShortError)
{
    const Env env;
    EXPECT_EQ(BIYOS_setenvintopt(env.get(), BIYOS_OPT_SEED, -1), BIYOS_ERR_BADARG);
    const std::string held = env.message();
    BIYOS_error error{};
    error.size = sizeof error;
    EXPECT_EQ(BIYOS_lasterror(nullptr, &error), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_lasterror(env.get(), nullptr), BIYOS_ERR_BADARG);
    error.size = sizeof error - 1;
    EXPECT_EQ(BIYOS_lasterror(env.get(), &error), BIYOS_ERR_BADARG);
    EXPECT_EQ(error.msg, nullptr);
    EXPECT_EQ(env.message(), held);
    EXPECT_EQ(last_error(env.get()).status, BIYOS_ERR_BADARG);
}

TEST(CApiTest, NativeRemove)
{
    const Env env;
    EXPECT_EQ(BIYOS_delenvldl(env.get(), "lapack"), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: factor brick 'lapack': is native, not removable");
}

TEST(CApiTest, NativeAdd)
{
    const Env env;
    const BIYOS_ldl table{.size = sizeof(BIYOS_ldl),
                          .analyse = analyse,
                          .factor = factor,
                          .solve = solve,
                          .newinst = nullptr,
                          .freeinst = nullptr,
                          .getflg = nullptr,
                          .improve = nullptr};
    EXPECT_EQ(BIYOS_addenvldl(env.get(), "multifrontal", &table, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(),
              "invalid argument: factor brick 'multifrontal': is already registered");
}

TEST(CApiTest, NativeOption)
{
    const Env env;
    EXPECT_EQ(BIYOS_setenvstropt(env.get(), BIYOS_OPT_LALDL, "multifrontal"), BIYOS_OK);
}
