/* Solves a linear problem in two variables and prints its solution.
   Guide: Getting started. */

#include <biyos/biyos.h>
#include <stdio.h>

static int build(BIYOS_model *mdl)
{
    const BIYOS_real lb[] = {0.0, 0.0};
    const BIYOS_real ub[] = {3.0, BIYOS_INF};
    const BIYOS_index fun[] = {0, 0, 1, 1, 2, 2};
    const BIYOS_index var[] = {0, 1, 0, 1, 0, 1};
    const BIYOS_real coef[] = {3.0, 2.0, 1.0, 1.0, 1.0, 3.0};
    const BIYOS_index obj = 0;
    const BIYOS_int dir = BIYOS_OBJSENSE_MAX;
    const BIYOS_index rows[] = {1, 2};
    const BIYOS_real limit[] = {4.0, 6.0};
    return BIYOS_addvar(mdl, 2, NULL, lb, ub, NULL) == BIYOS_OK &&
           BIYOS_addfun(mdl, 3, NULL) == BIYOS_OK &&
           BIYOS_addlinterm(mdl, 6, fun, var, coef) == BIYOS_OK &&
           BIYOS_addobj(mdl, 1, &obj, &dir, NULL, NULL, NULL) == BIYOS_OK &&
           BIYOS_addcon(mdl, 2, rows, NULL, limit, NULL) == BIYOS_OK;
}

static int solve(BIYOS_model *mdl)
{
    BIYOS_result *res = NULL;
    BIYOS_real obj = 0.0;
    BIYOS_real x[2] = {0.0, 0.0};
    int done = BIYOS_solve(mdl, &res) == BIYOS_OK &&
               BIYOS_getresclm(res) == BIYOS_CLM_GLOBAL &&
               BIYOS_getresobj(res, &obj) == BIYOS_OK &&
               BIYOS_getresxrg(res, 0, 2, x) == BIYOS_OK;
    if (done)
    {
        printf("objective %.3f\n", obj);
        printf("x = %.3f, y = %.3f\n", x[0], x[1]);
    }
    BIYOS_freeres(res);
    return done;
}

int main(void)
{
    BIYOS_env *env = NULL;
    BIYOS_model *mdl = NULL;
    int done = BIYOS_newenv(&env) == BIYOS_OK &&
               BIYOS_newmdl(env, &mdl) == BIYOS_OK && build(mdl) &&
               solve(mdl);
    BIYOS_freemdl(mdl);
    BIYOS_freeenv(env);
    return done ? 0 : 1;
}
