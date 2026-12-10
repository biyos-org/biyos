/* Solves a two-variable quadratic program with one linear constraint and
   prints the claim, the solution, the multiplier and the result's tests.
   Guide: Solving. */

#include <biyos/biyos.h>
#include <stdio.h>

static int build(BIYOS_model *mdl)
{
    const BIYOS_real lb[] = {0.0, 0.0};
    const BIYOS_real ub = 2.0;
    const BIYOS_index obj = 0;
    const BIYOS_index row = 1;
    const BIYOS_real cst = 5.0;
    const BIYOS_index fun[] = {0, 0, 1, 1};
    const BIYOS_index var[] = {0, 1, 0, 1};
    const BIYOS_real lin[] = {-2.0, -4.0, 1.0, 1.0};
    const BIYOS_real quad[] = {1.0, 1.0};
    return BIYOS_addvar(mdl, 2, NULL, lb, NULL, NULL) == BIYOS_OK &&
           BIYOS_addfun(mdl, 2, NULL) == BIYOS_OK &&
           BIYOS_addcstsp(mdl, 1, &obj, &cst) == BIYOS_OK &&
           BIYOS_addlinterm(mdl, 4, fun, var, lin) == BIYOS_OK &&
           BIYOS_addquadterm(mdl, 2, fun, var, var, quad) == BIYOS_OK &&
           BIYOS_addcon(mdl, 1, &row, NULL, &ub, NULL) == BIYOS_OK &&
           BIYOS_addobj(mdl, 1, &obj, NULL, NULL, NULL, NULL) == BIYOS_OK;
}

static int report(const BIYOS_result *res)
{
    BIYOS_real obj = 0.0;
    BIYOS_real x[2];
    BIYOS_real y = 0.0;
    if (BIYOS_getresobj(res, &obj) != BIYOS_OK ||
        BIYOS_getresxrg(res, 0, 2, x) != BIYOS_OK ||
        BIYOS_getresconmulrg(res, 0, 1, &y) != BIYOS_OK)
    {
        return 0;
    }
    printf("objective %.3f at (%.3f, %.3f)\n", obj, x[0], x[1]);
    printf("row multiplier %.3f\n", y);
    return 1;
}

static int print_test(const BIYOS_result *res, BIYOS_index i)
{
    const char *verdict[] = {"unknown", "held", "failed", "unchecked"};
    char name[32];
    size_t len = 0;
    BIYOS_int vrd = 0;
    BIYOS_status status =
        BIYOS_getrestest(res, i, NULL, &vrd, NULL, NULL, NULL, NULL, NULL);
    if (status == BIYOS_OK)
    {
        status = BIYOS_getrestestname(res, i, sizeof name, name, &len);
    }
    if (status == BIYOS_OK)
    {
        int known = vrd >= BIYOS_VRD_PASS && vrd <= BIYOS_VRD_SKIP;
        printf("%s %s\n", name, verdict[known ? vrd : 0]);
    }
    return status == BIYOS_OK;
}

static int print_tests(const BIYOS_result *res)
{
    for (BIYOS_index i = 0; i < BIYOS_getnrestest(res); ++i)
    {
        if (!print_test(res, i))
        {
            return 0;
        }
    }
    return 1;
}

static int solve(BIYOS_model *mdl)
{
    BIYOS_result *res = NULL;
    if (BIYOS_solve(mdl, &res) != BIYOS_OK)
    {
        return 0;
    }
    BIYOS_int trm = BIYOS_getrestrm(res);
    BIYOS_int clm = BIYOS_getresclm(res);
    printf("termination %d, claim %d\n", (int)trm, (int)clm);
    int read = (clm == BIYOS_CLM_NONE || report(res)) && print_tests(res);
    BIYOS_freeres(res);
    return read;
}

int main(void)
{
    BIYOS_env *env = NULL;
    BIYOS_model *mdl = NULL;
    if (BIYOS_newenv(&env) != BIYOS_OK)
    {
        return 1;
    }
    int done =
        BIYOS_newmdl(env, &mdl) == BIYOS_OK && build(mdl) && solve(mdl);
    if (!done)
    {
        BIYOS_error error = {.size = sizeof error};
        BIYOS_lasterror(env, &error);
        fprintf(stderr, "%s\n", error.msg);
    }
    BIYOS_freemdl(mdl);
    BIYOS_freeenv(env);
    return done ? 0 : 1;
}
