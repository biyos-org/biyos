/* Solves a linear model with two integer variables by a tree search and
   prints the claim, the point, the bound and the number of nodes. Guide:
   Integer variables. */

#include <biyos/biyos.h>
#include <stdio.h>

static int build(BIYOS_model *mdl)
{
    const BIYOS_int knd[] = {BIYOS_VARKND_INT, BIYOS_VARKND_INT};
    const BIYOS_real lb[] = {0.0, 0.0};
    const BIYOS_real ub[] = {5.0, 5.0};
    const BIYOS_index obj = 0;
    const BIYOS_int sense = BIYOS_OBJSENSE_MAX;
    const BIYOS_index row[] = {1, 2};
    const BIYOS_real limit[] = {24.0, 6.0};
    const BIYOS_index fun[] = {0, 0, 1, 1, 2, 2};
    const BIYOS_index var[] = {0, 1, 0, 1, 0, 1};
    const BIYOS_real lin[] = {5.0, 4.0, 6.0, 4.0, 1.0, 2.0};
    return BIYOS_addvar(mdl, 2, knd, lb, ub, NULL) == BIYOS_OK &&
           BIYOS_addfun(mdl, 3, NULL) == BIYOS_OK &&
           BIYOS_addlinterm(mdl, 6, fun, var, lin) == BIYOS_OK &&
           BIYOS_addcon(mdl, 2, row, NULL, limit, NULL) == BIYOS_OK &&
           BIYOS_addobj(mdl, 1, &obj, &sense, NULL, NULL, NULL) == BIYOS_OK;
}

static int report(const BIYOS_result *res)
{
    BIYOS_real obj = 0.0;
    BIYOS_real bnd = 0.0;
    BIYOS_real x[2];
    const long long nodes = BIYOS_getnresnode(res);
    if (BIYOS_getresobj(res, &obj) != BIYOS_OK ||
        BIYOS_getresbnd(res, &bnd) != BIYOS_OK ||
        BIYOS_getresxrg(res, 0, 2, x) != BIYOS_OK)
    {
        return 0;
    }
    printf("objective %.3f at (%d, %d)\n", obj, (int)x[0], (int)x[1]);
    printf("bound %.3f after %lld nodes\n", bnd, nodes);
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
    int read = BIYOS_getresprim(res) == BIYOS_RES_NONE || report(res);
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
