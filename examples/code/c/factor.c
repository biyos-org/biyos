/* Writes a diagonal LDL solver as a table of callbacks, runs it on a
   2x2 matrix, then registers and selects it on an environment.
   Guide: Linear solvers. */

#include <biyos/biyos.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct Diagonal
{
    BIYOS_index n;
    BIYOS_real *pivot;
} Diagonal;

static int analyse(BIYOS_index n,
                   const BIYOS_offset *cnt,
                   const BIYOS_index *row,
                   const BIYOS_int *sign,
                   const BIYOS_index *pair,
                   const BIYOS_index *order,
                   const BIYOS_real *scale,
                   void *inst)
{
    Diagonal *diagonal = inst;
    (void)row;
    (void)sign;
    (void)pair;
    (void)order;
    (void)scale;
    for (BIYOS_index j = 0; j < n; ++j)
    {
        if (cnt[j] != 1)
        {
            return -1;
        }
    }
    free(diagonal->pivot);
    diagonal->pivot = malloc((size_t)n * sizeof(BIYOS_real));
    diagonal->n = n;
    return diagonal->pivot == NULL ? -1 : 0;
}

static int factor(const BIYOS_real *val, BIYOS_ldlrep *rep, void *inst)
{
    Diagonal *diagonal = inst;
    for (BIYOS_index j = 0; j < diagonal->n; ++j)
    {
        diagonal->pivot[j] = val[j];
        if (val[j] > 0.0)
        {
            ++rep->npos;
        }
        else if (val[j] < 0.0)
        {
            ++rep->nneg;
        }
        else
        {
            rep->zeroidx[rep->nzero++] = j;
        }
    }
    rep->rank = rep->npos + rep->nneg;
    rep->clm = BIYOS_LDLCLM_EXACT;
    return 0;
}

static int solve(BIYOS_index nrhs, BIYOS_real *rhs, void *inst)
{
    Diagonal *diagonal = inst;
    for (BIYOS_index k = 0; k < nrhs * diagonal->n; ++k)
    {
        rhs[k] /= diagonal->pivot[k % diagonal->n];
    }
    return 0;
}

static int newinst(void *data, void **inst)
{
    (void)data;
    *inst = calloc(1, sizeof(Diagonal));
    return *inst == NULL ? -1 : 0;
}

static void freeinst(void *inst)
{
    Diagonal *diagonal = inst;
    free(diagonal->pivot);
    free(diagonal);
}

static int getflg(BIYOS_mask *flg, void *data)
{
    (void)data;
    *flg = BIYOS_LDLFLG_INRT | BIYOS_LDLFLG_REENT | BIYOS_LDLFLG_INVAR;
    return 0;
}

static const BIYOS_ldl table = {
    sizeof(BIYOS_ldl),
    analyse,
    factor,
    solve,
    newinst,
    freeinst,
    getflg,
    NULL,
};

static int run_table(void)
{
    const BIYOS_offset cnt[] = {1, 1};
    const BIYOS_index row[] = {0, 1};
    const BIYOS_real val[] = {2.0, -4.0};
    BIYOS_real rhs[] = {1.0, 1.0};
    BIYOS_index zeroidx[2];
    BIYOS_ldlrep rep =
        {sizeof rep, zeroidx, BIYOS_LDLCLM_NONE, 0, 0, 0, 0, 0, 0};
    void *inst = NULL;
    int done =
        table.newinst(NULL, &inst) == 0 &&
        table.analyse(2, cnt, row, NULL, NULL, NULL, NULL, inst) == 0 &&
        table.factor(val, &rep, inst) == 0 &&
        table.solve(1, rhs, inst) == 0;
    printf("inertia %d %d %d, solution %g %g\n",
           (int)rep.npos,
           (int)rep.nneg,
           (int)rep.nzero,
           rhs[0],
           rhs[1]);
    if (inst != NULL)
    {
        table.freeinst(inst);
    }
    return done && rep.npos == 1 && rep.nneg == 1 && rhs[0] > 0.0 &&
           rhs[1] < 0.0;
}

static int select_diagonal(BIYOS_env *env)
{
    return BIYOS_addenvldl(env, "diagonal", &table, NULL) == BIYOS_OK &&
           BIYOS_setenvstropt(env, BIYOS_OPT_LALDL, "diagonal") == BIYOS_OK;
}

int main(void)
{
    BIYOS_env *env = NULL;
    int done = BIYOS_newenv(&env) == BIYOS_OK && select_diagonal(env) &&
               run_table() && BIYOS_delenvldl(env, "diagonal") == BIYOS_OK;
    BIYOS_freeenv(env);
    return done ? 0 : 1;
}
