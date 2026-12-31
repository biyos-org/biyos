#include "biyos/biyos.h"

#include <stddef.h>
#include <string.h>

extern char index_size[sizeof(BIYOS_index) == 4 ? 1 : -1];
extern char int_size[sizeof(BIYOS_int) == 4 ? 1 : -1];
extern char offset_size[sizeof(BIYOS_offset) == 8 ? 1 : -1];
extern char real_size[sizeof(BIYOS_real) == 8 ? 1 : -1];
extern char mask_size[sizeof(BIYOS_mask) == 8 ? 1 : -1];
extern char node_size[sizeof(BIYOS_getnresnode(NULL)) == 8 ? 1 : -1];
extern char mask_sign[(BIYOS_mask)-1 > 0 ? 1 : -1];
extern char error_size[offsetof(BIYOS_error, size) == 0 ? 1 : -1];
extern char error_status[offsetof(BIYOS_error, status) == sizeof(size_t) ? 1 : -1];
extern char error_mdl[offsetof(BIYOS_error, mdl) == 2 * sizeof(void *) ? 1 : -1];
extern char error_msg[offsetof(BIYOS_error, msg) == 3 * sizeof(void *) ? 1 : -1];
extern char error_end[sizeof(BIYOS_error) == 4 * sizeof(void *) ? 1 : -1];
extern char request_size[offsetof(BIYOS_cbreq, size) == 0 ? 1 : -1];
extern char request_mdl[offsetof(BIYOS_cbreq, mdl) == sizeof(size_t) ? 1 : -1];
extern char request_cb[offsetof(BIYOS_cbreq, cb) == 2 * sizeof(void *) ? 1 : -1];
extern char request_thread[offsetof(BIYOS_cbreq, thread) == 2 * sizeof(void *) + 4 ? 1 : -1];
extern char request_x[offsetof(BIYOS_cbreq, x) == 2 * sizeof(void *) + 8 ? 1 : -1];
extern char request_w[offsetof(BIYOS_cbreq, w) == 3 * sizeof(void *) + 8 ? 1 : -1];
extern char request_v[offsetof(BIYOS_cbreq, v) == 4 * sizeof(void *) + 8 ? 1 : -1];
extern char request_end[sizeof(BIYOS_cbreq) == 5 * sizeof(void *) + 8 ? 1 : -1];
extern char report_size[offsetof(BIYOS_ldlrep, size) == 0 ? 1 : -1];
extern char report_zeroidx[offsetof(BIYOS_ldlrep, zeroidx) == sizeof(size_t) ? 1 : -1];
extern char report_clm[offsetof(BIYOS_ldlrep, clm) == 2 * sizeof(void *) ? 1 : -1];
extern char report_npos[offsetof(BIYOS_ldlrep, npos) == 2 * sizeof(void *) + 4 ? 1 : -1];
extern char report_nneg[offsetof(BIYOS_ldlrep, nneg) == 2 * sizeof(void *) + 8 ? 1 : -1];
extern char report_nzero[offsetof(BIYOS_ldlrep, nzero) == 2 * sizeof(void *) + 12 ? 1 : -1];
extern char report_rank[offsetof(BIYOS_ldlrep, rank) == 2 * sizeof(void *) + 16 ? 1 : -1];
extern char report_npert[offsetof(BIYOS_ldlrep, npert) == 2 * sizeof(void *) + 20 ? 1 : -1];
extern char report_ndelay[offsetof(BIYOS_ldlrep, ndelay) == 2 * sizeof(void *) + 24 ? 1 : -1];
extern char report_end[sizeof(BIYOS_ldlrep) == (2 * sizeof(void *) + 28 + sizeof(void *) - 1) /
                                                   sizeof(void *) * sizeof(void *)
                           ? 1
                           : -1];
extern char factor_size[offsetof(BIYOS_ldl, size) == 0 ? 1 : -1];
extern char factor_analyse[offsetof(BIYOS_ldl, analyse) == sizeof(size_t) ? 1 : -1];
extern char factor_factor[offsetof(BIYOS_ldl, factor) == 2 * sizeof(void *) ? 1 : -1];
extern char factor_solve[offsetof(BIYOS_ldl, solve) == 3 * sizeof(void *) ? 1 : -1];
extern char factor_newinst[offsetof(BIYOS_ldl, newinst) == 4 * sizeof(void *) ? 1 : -1];
extern char factor_freeinst[offsetof(BIYOS_ldl, freeinst) == 5 * sizeof(void *) ? 1 : -1];
extern char factor_getflg[offsetof(BIYOS_ldl, getflg) == 6 * sizeof(void *) ? 1 : -1];
extern char factor_improve[offsetof(BIYOS_ldl, improve) == 7 * sizeof(void *) ? 1 : -1];
extern char factor_end[sizeof(BIYOS_ldl) == 8 * sizeof(void *) ? 1 : -1];
extern char flag_inertia[BIYOS_LDLFLG_INRT == 1 ? 1 : -1];
extern char flag_reentrant[BIYOS_LDLFLG_REENT == 2 ? 1 : -1];
extern char flag_repeatable[BIYOS_LDLFLG_DET == 4 ? 1 : -1];
extern char flag_invariant[BIYOS_LDLFLG_INVAR == 8 ? 1 : -1];
extern char flag_quasidefinite[BIYOS_LDLFLG_QDEF == 16 ? 1 : -1];

#if !defined(BIYOS_INF)
#error "BIYOS_INF must be defined"
#endif
#if !defined(BIYOS_OK) || BIYOS_OK != 0
#error "BIYOS_OK must be zero"
#endif
#if !defined(BIYOS_DENSE) || BIYOS_DENSE != -1
#error "BIYOS_DENSE must be minus one"
#endif
#if BIYOS_ERR_BADARG > -100 || BIYOS_ERR_BADARG < -199
#error "BIYOS_ERR_BADARG must be a caller error"
#endif
#if BIYOS_ERR_BADFILE > -200 || BIYOS_ERR_BADFILE < -299
#error "BIYOS_ERR_BADFILE must be a model error"
#endif
#if BIYOS_ERR_NOTSUP > -200 || BIYOS_ERR_NOTSUP < -299
#error "BIYOS_ERR_NOTSUP must be a model error"
#endif
#if BIYOS_ERR_BUSY > -200 || BIYOS_ERR_BUSY < -299
#error "BIYOS_ERR_BUSY must be a model error"
#endif
#if BIYOS_ERR_INUSE > -200 || BIYOS_ERR_INUSE < -299
#error "BIYOS_ERR_INUSE must be a model error"
#endif
#if BIYOS_ERR_CALLBACK > -300 || BIYOS_ERR_CALLBACK < -399
#error "BIYOS_ERR_CALLBACK must be a user code error"
#endif
#if BIYOS_ERR_BRICK > -300 || BIYOS_ERR_BRICK < -399
#error "BIYOS_ERR_BRICK must be a user code error"
#endif
#if BIYOS_ERR_NOMEMORY > -400 || BIYOS_ERR_NOMEMORY < -499
#error "BIYOS_ERR_NOMEMORY must be a resource error"
#endif
#if BIYOS_ERR_FILEIO > -400 || BIYOS_ERR_FILEIO < -499
#error "BIYOS_ERR_FILEIO must be a resource error"
#endif
#if BIYOS_ERR_INTERNAL > -500 || BIYOS_ERR_INTERNAL < -599
#error "BIYOS_ERR_INTERNAL must be an internal error"
#endif
#if BIYOS_OPT_SEED != 1 || BIYOS_OPT_MAXTIME != 2 || BIYOS_OPT_CHK != 3 ||                         \
    BIYOS_OPT_PRESOLVE != 4 || BIYOS_OPT_REPRO != 5 || BIYOS_OPT_FEASTOLABS != 6 ||                \
    BIYOS_OPT_FEASTOLREL != 7 || BIYOS_OPT_INTTOL != 8 || BIYOS_OPT_ZEROTOL != 9 ||                \
    BIYOS_OPT_MAXCPUTIME != 10 || BIYOS_OPT_THREADS != 11 || BIYOS_OPT_CMPTOLABS != 12 ||          \
    BIYOS_OPT_CMPTOLREL != 13 || BIYOS_OPT_LAORDER != 14 || BIYOS_OPT_LASCALE != 15 ||             \
    BIYOS_OPT_LARUIZSWEEPS != 16 || BIYOS_OPT_LARUIZTOL != 17 || BIYOS_OPT_LALDL != 18 ||          \
    BIYOS_OPT_LAPIVTOL != 19 || BIYOS_OPT_LAPIVZERO != 20 || BIYOS_OPT_LAQDDELTA != 21 ||          \
    BIYOS_OPT_LAKERNEL != 22 || BIYOS_OPT_LAREFINE != 23 || BIYOS_OPT_LAREFINETOL != 24 ||         \
    BIYOS_OPT_LAREFINERATIO != 25 || BIYOS_OPT_LAREFINECAP != 26 || BIYOS_OPT_FD != 27 ||          \
    BIYOS_OPT_FDNOISE != 28 || BIYOS_OPT_STOPPING != 29 || BIYOS_OPT_STATTOLABS != 30 ||           \
    BIYOS_OPT_STATTOLREL != 31 || BIYOS_OPT_COMPLTOLABS != 32 || BIYOS_OPT_COMPLTOLREL != 33 ||    \
    BIYOS_OPT_MAXITER != 34 || BIYOS_OPT_IPMKKT != 35 || BIYOS_OPT_IPMCORRECT != 36 ||             \
    BIYOS_OPT_IPMBARRIER != 37 || BIYOS_OPT_IPMSTEP != 38 || BIYOS_OPT_IPMGLOBALIZE != 39 ||       \
    BIYOS_OPT_IPMSTART != 40 || BIYOS_OPT_IPMHESSIAN != 41 || BIYOS_OPT_GAPTOLABS != 42 ||         \
    BIYOS_OPT_GAPTOLREL != 43 || BIYOS_OPT_IPMBARPOWER != 44 || BIYOS_OPT_IPMBARLOW != 45 ||       \
    BIYOS_OPT_IPMBARHIGH != 46 || BIYOS_OPT_IPMBARMODE != 47 || BIYOS_OPT_IPMBARRATIO != 48 ||     \
    BIYOS_OPT_IPMBARWIN != 49 || BIYOS_OPT_IPMBARFALL != 50 || BIYOS_OPT_IPMBARGUARD != 51 ||      \
    BIYOS_OPT_IPMRESTORE != 52 || BIYOS_OPT_IPMKKTDENSE != 53 || BIYOS_OPT_PREFIXED != 54 ||       \
    BIYOS_OPT_PREEMPTY != 55 || BIYOS_OPT_PRESINGLE != 56 || BIYOS_OPT_NODESEL != 57 ||            \
    BIYOS_OPT_OPTGAPABS != 58 || BIYOS_OPT_OPTGAPREL != 59 || BIYOS_OPT_MAXNODES != 60 ||          \
    BIYOS_OPT_BRANCHRULE != 61 || BIYOS_OPT_IPMPAIRS != 62 || BIYOS_OPT_PREDUP != 63 ||            \
    BIYOS_OPT_PROPPASSES != 64 || BIYOS_OPT_PROPTIGHTEN != 65 || BIYOS_OPT_PREFREE != 66
#error "a public option id changed"
#endif
#if BIYOS_OPTKND_BOOL != 1 || BIYOS_OPTKND_INT != 2 || BIYOS_OPTKND_DBL != 3 ||                    \
    BIYOS_OPTKND_STR != 4 || BIYOS_OPTKND_ENUM != 5 || BIYOS_OPTKND_FLG != 6
#error "a public option kind changed"
#endif
#if !defined(BIYOS_OPTSRC_MDL) || BIYOS_OPTSRC_MDL != 1 || BIYOS_OPTSRC_ENV != 2 ||                \
    BIYOS_OPTSRC_DFLT != 3
#error "a public option source changed"
#endif
#if !defined(BIYOS_OPTSCOPE_MDL) || BIYOS_OPTSCOPE_MDL != 1 || BIYOS_OPTSCOPE_ENV != 2
#error "a public option scope changed"
#endif
#if !defined(BIYOS_CHK_NONE) || BIYOS_CHK_NONE != 1 || BIYOS_CHK_CHEAP != 2 || BIYOS_CHK_FULL != 3
#error "a public checking value changed"
#endif
#if !defined(BIYOS_FD_FORWARD) || BIYOS_FD_FORWARD != 1 || BIYOS_FD_CENTRAL != 2
#error "a public difference scheme changed"
#endif
#if !defined(BIYOS_STOP_AUTO) || BIYOS_STOP_AUTO != 1 || BIYOS_STOP_KKT != 2 || BIYOS_STOP_GAP != 3
#error "a public stopping preset changed"
#endif
#if !defined(BIYOS_BARMODE_ADAPTIVE) || BIYOS_BARMODE_ADAPTIVE != 1 || BIYOS_BARMODE_FREE != 2
#error "a public barrier mode changed"
#endif
#if BIYOS_EVTKND_MSG != 1 || BIYOS_EVTKND_INV != 2 || BIYOS_EVTKND_SPAN != 3 ||                    \
    BIYOS_EVTKND_ITER != 4 || BIYOS_EVTKND_NODE != 5 || BIYOS_EVTKND_SOL != 6
#error "a public event kind changed"
#endif
#if BIYOS_EVTLVL_DBG != 1 || BIYOS_EVTLVL_INFO != 2 || BIYOS_EVTLVL_WARN != 3 ||                   \
    BIYOS_EVTLVL_ERR != 4
#error "a public level changed"
#endif

#if !defined(BIYOS_TRM_NONE) || BIYOS_TRM_NONE != 0 || BIYOS_TRM_OPTIMAL != 101 ||                 \
    BIYOS_TRM_LOCAL != 102 || BIYOS_TRM_NEARLOCAL != 103 || BIYOS_TRM_ITERLIM != 201 ||            \
    BIYOS_TRM_TIMELIM != 202 || BIYOS_TRM_CPULIM != 203 || BIYOS_TRM_EVALLIM != 204 ||             \
    BIYOS_TRM_STOP != 205 || BIYOS_TRM_NODELIM != 206 || BIYOS_TRM_INFEAS != 301 ||                \
    BIYOS_TRM_LOCINFEAS != 302 || BIYOS_TRM_UNBND != 303 || BIYOS_TRM_SLOW != 401 ||               \
    BIYOS_TRM_NUMERIC != 402
#error "a public termination changed"
#endif
#if !defined(BIYOS_RES_NONE) || BIYOS_RES_NONE != 0 || BIYOS_RES_FEAS != 1 ||                      \
    BIYOS_RES_NEARFEAS != 2 || BIYOS_RES_INFEAS != 3 || BIYOS_RES_CER != 4 ||                      \
    BIYOS_RES_NEARCER != 5 || BIYOS_RES_UNKNOWN != 6
#error "a public result status changed"
#endif
#if !defined(BIYOS_CLM_NONE) || BIYOS_CLM_NONE != 0 || BIYOS_CLM_LOCAL != 1 || BIYOS_CLM_GLOBAL != 2
#error "a public claim changed"
#endif
#if !defined(BIYOS_FIT_NONE) || BIYOS_FIT_NONE != 0 || BIYOS_FIT_EXACT != 1 || BIYOS_FIT_TOL != 2
#error "a public fit changed"
#endif
#if !defined(BIYOS_TESTKND_CONV) || BIYOS_TESTKND_CONV != 1 || BIYOS_TESTKND_LIM != 2 ||           \
    BIYOS_TESTKND_DET != 3
#error "a public test kind changed"
#endif
#if !defined(BIYOS_VRD_PASS) || BIYOS_VRD_PASS != 1 || BIYOS_VRD_FAIL != 2 || BIYOS_VRD_SKIP != 3
#error "a public verdict changed"
#endif
#if !defined(BIYOS_VARKND_CONT) || BIYOS_VARKND_CONT != 1 || BIYOS_VARKND_BIN != 2 ||              \
    BIYOS_VARKND_INT != 3 || BIYOS_VARKND_SEMICONT != 4 || BIYOS_VARKND_SEMIINT != 5
#error "a public variable kind changed"
#endif
#if !defined(BIYOS_OBJSENSE_MIN) || BIYOS_OBJSENSE_MIN != 1 || BIYOS_OBJSENSE_MAX != 2
#error "a public objective sense changed"
#endif
#if !defined(BIYOS_FILEFMT_MPS) || BIYOS_FILEFMT_MPS != 1 || BIYOS_FILEFMT_FIXMPS != 2 ||          \
    BIYOS_FILEFMT_NL != 3 || BIYOS_FILEFMT_BYS != 4 || BIYOS_FILEFMT_CBF != 5
#error "a public file format changed"
#endif
#if !defined(BIYOS_SOSKND_ONE) || BIYOS_SOSKND_ONE != 1 || BIYOS_SOSKND_TWO != 2
#error "a public set kind changed"
#endif
#if !defined(BIYOS_CONEKND_NONNEG) || BIYOS_CONEKND_NONNEG != 1 || BIYOS_CONEKND_SOC != 2 ||       \
    BIYOS_CONEKND_RSOC != 3 || BIYOS_CONEKND_EXP != 4 || BIYOS_CONEKND_DEXP != 5 ||                \
    BIYOS_CONEKND_POW != 6 || BIYOS_CONEKND_DPOW != 7 || BIYOS_CONEKND_PSD != 8
#error "a public cone kind changed"
#endif
#if !defined(BIYOS_OP_CONST) || BIYOS_OP_CONST != 1 || BIYOS_OP_VAR != 2 || BIYOS_OP_SUM != 3 ||   \
    BIYOS_OP_PROD != 4 || BIYOS_OP_NEG != 5 || BIYOS_OP_DIV != 6 || BIYOS_OP_CPOW != 7 ||          \
    BIYOS_OP_POW != 8 || BIYOS_OP_EXP != 9 || BIYOS_OP_LOG != 10 || BIYOS_OP_SQRT != 11 ||         \
    BIYOS_OP_SIN != 12 || BIYOS_OP_COS != 13 || BIYOS_OP_TAN != 14 || BIYOS_OP_ABS != 15 ||        \
    BIYOS_OP_MAX != 16 || BIYOS_OP_MIN != 17 || BIYOS_OP_ASIN != 18 || BIYOS_OP_ACOS != 19 ||      \
    BIYOS_OP_ATAN != 20 || BIYOS_OP_SINH != 21 || BIYOS_OP_COSH != 22 || BIYOS_OP_TANH != 23 ||    \
    BIYOS_OP_ASINH != 24 || BIYOS_OP_ACOSH != 25 || BIYOS_OP_ATANH != 26 || BIYOS_OP_ENT != 27 ||  \
    BIYOS_OP_SPOW != 28 || BIYOS_OP_ERF != 29 || BIYOS_OP_NODE != 30 || BIYOS_OP_PWL != 31 ||      \
    BIYOS_OP_KEEP != 32 || BIYOS_OP_REF != 33 || BIYOS_OP_ATAN2 != 34 || BIYOS_OP_LE != 35 ||      \
    BIYOS_OP_GE != 36 || BIYOS_OP_EQ != 37 || BIYOS_OP_LT != 38 || BIYOS_OP_GT != 39 ||            \
    BIYOS_OP_NE != 40 || BIYOS_OP_AND != 41 || BIYOS_OP_OR != 42 || BIYOS_OP_NOT != 43 ||          \
    BIYOS_OP_IF != 44
#error "a public operator changed"
#endif
#if !defined(BIYOS_LDLCLM_NONE) || BIYOS_LDLCLM_NONE != 0 || BIYOS_LDLCLM_EXACT != 1 ||            \
    BIYOS_LDLCLM_NEAR != 2
#error "a public factor claim changed"
#endif

static void count(const BIYOS_event *event, void *data)
{
    int *errors = data;
    if (BIYOS_getevtlvl(event) == BIYOS_EVTLVL_ERR)
    {
        ++*errors;
    }
}

static BIYOS_status use_functions(BIYOS_model *model)
{
    const double constants[2] = {1.0, 2.0};
    const int64_t counts[2] = {2, 1};
    const int variables[3] = {1, 0, 1};
    const double values[3] = {1.0, 2.0, 3.0};
    int64_t found[2] = {-1, -1};
    int held[3] = {-1, -1, -1};
    double kept[3] = {0.0, 0.0, 0.0};
    int map[2] = {-1, -1};
    BIYOS_index first = -1;
    BIYOS_index functions = 0;
    if (BIYOS_addfun(model, 2, &first) != BIYOS_OK || first != 0 ||
        BIYOS_getnfun(model, &functions) != BIYOS_OK || functions != 2 ||
        BIYOS_delfunsp(model, 0, NULL, map) != BIYOS_OK || map[1] != 1 ||
        BIYOS_delfunrg(model, 2, 2, NULL) != BIYOS_OK ||
        BIYOS_setcstrg(model, 0, 2, constants) != BIYOS_OK ||
        BIYOS_addrlintermrg(model, 0, 2, counts, variables, values) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_getrlintermrg(model, 0, 2, 3, found, held, kept) != BIYOS_OK || found[0] != 2 ||
        found[1] != 1 || held[0] != 0 || held[1] != 1)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_linear(BIYOS_model *model)
{
    const int functions[1] = {1};
    const int variables[1] = {0};
    const double values[1] = {4.0};
    int64_t counts[2] = {-1, -1};
    BIYOS_offset needed = -1;
    int held[4] = {-1, -1, -1, -1};
    if (BIYOS_addlinterm(model, 1, functions, variables, values) != BIYOS_OK ||
        BIYOS_addrlintermsp(model, 0, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_addclintermsp(model, 0, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getrlintermrg(model, 0, 2, 4, counts, held, NULL) != BIYOS_OK || counts[1] != 2 ||
        held[2] != 0 || held[3] != 1)
    {
        return BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_getnclintermrg(model, 1, 2, &needed) != BIYOS_OK || needed != 2 ||
        BIYOS_getclintermrg(model, 1, 2, 2, counts, held, NULL) != BIYOS_OK || counts[0] != 2 ||
        held[0] != 0 || held[1] != 1)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_quadratic(BIYOS_model *model)
{
    const int functions[1] = {1};
    const int64_t count[1] = {2};
    const int firsts[2] = {1, 0};
    const int seconds[2] = {0, 0};
    const double values[2] = {2.0, 1.0};
    int64_t counts[2] = {-1, -1};
    BIYOS_offset terms = -1;
    int columns[2] = {-1, -1};
    int held[2] = {-1, -1};
    int paired[2] = {-1, -1};
    BIYOS_status status = BIYOS_addquadtermrg(model, 1, 2, count, firsts, seconds, values);
    if (status == BIYOS_OK)
    {
        status = BIYOS_addquadtermsp(model, 0, NULL, NULL, NULL, NULL, NULL);
    }
    if (status == BIYOS_OK)
    {
        status = BIYOS_getquadtermrg(model, 0, 2, 2, counts, held, paired, NULL);
    }
    if (status == BIYOS_OK)
    {
        status = BIYOS_getquadtermsp(model, 1, functions, 2, &terms, NULL, columns, NULL);
    }
    if (status != BIYOS_OK || terms != 2 || counts[0] != 0 || counts[1] != 2 || held[1] != 0 ||
        paired[1] != 1 || columns[1] != 1)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_constraints(BIYOS_model *model)
{
    const int functions[2] = {1, 1};
    const double lower[2] = {0.0, -1.0};
    const int indices[1] = {1};
    int found[2] = {-1, -1};
    int map[2] = {-1, -1};
    double tolerances[2] = {9.0, 9.0};
    BIYOS_index first = -1;
    BIYOS_index constraints = 0;
    if (BIYOS_addcon(model, 2, functions, lower, NULL, &first) != BIYOS_OK || first != 0 ||
        BIYOS_setconbndsp(model, 1, indices, NULL, lower) != BIYOS_OK ||
        BIYOS_getncon(model, &constraints) != BIYOS_OK || constraints != 2 ||
        BIYOS_getconrg(model, 0, 2, found, NULL, NULL) != BIYOS_OK || found[1] != 1 ||
        BIYOS_setcontolsp(model, 1, indices, NULL, lower) != BIYOS_OK ||
        BIYOS_setcontolrg(model, 0, 1, lower, NULL) != BIYOS_OK ||
        BIYOS_getcontolsp(model, 1, indices, tolerances, NULL) != BIYOS_OK ||
        BIYOS_getcontolrg(model, 0, 2, NULL, tolerances) != BIYOS_OK ||
        BIYOS_delcontolsp(model, 1, indices) != BIYOS_OK ||
        BIYOS_delcontolrg(model, 0, 2) != BIYOS_OK ||
        BIYOS_setconmulstartsp(model, 1, indices, lower) != BIYOS_OK ||
        BIYOS_setconmulstartrg(model, 0, 2, lower) != BIYOS_OK ||
        BIYOS_getconmulstartsp(model, 1, indices, tolerances) != BIYOS_OK ||
        BIYOS_getconmulstartrg(model, 0, 2, tolerances) != BIYOS_OK ||
        BIYOS_delconmulstartsp(model, 1, indices) != BIYOS_OK ||
        BIYOS_delconmulstartrg(model, 0, 2) != BIYOS_OK ||
        BIYOS_delconsp(model, 0, NULL, map) != BIYOS_OK || map[1] != 1 ||
        BIYOS_delconrg(model, 2, 2, NULL) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_objectives(BIYOS_model *model)
{
    const int functions[2] = {0, 1};
    const int senses[2] = {BIYOS_OBJSENSE_MAX, BIYOS_OBJSENSE_MIN};
    const double weights[1] = {2.0};
    const int indices[1] = {1};
    int found[2] = {-1, -1};
    int priorities[2] = {-1, -1};
    int map[2] = {-1, -1};
    BIYOS_index first = -1;
    BIYOS_index objectives = 0;
    BIYOS_status status = BIYOS_addobj(model, 2, functions, senses, NULL, NULL, &first);
    if (status == BIYOS_OK)
    {
        status = BIYOS_setobjcoefsp(model, 1, indices, weights);
    }
    if (status == BIYOS_OK)
    {
        status = BIYOS_setobjpriosp(model, 1, indices, indices);
    }
    if (status == BIYOS_OK)
    {
        status = BIYOS_getobjpriosp(model, 1, indices, priorities);
    }
    if (status == BIYOS_OK && priorities[0] != 1)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (status == BIYOS_OK)
    {
        status = BIYOS_getnobj(model, &objectives);
    }
    if (status == BIYOS_OK)
    {
        status = BIYOS_getobjrg(model, 0, 2, NULL, found, priorities, NULL);
    }
    if (status != BIYOS_OK || first != 0 || objectives != 2 || found[0] != BIYOS_OBJSENSE_MAX ||
        found[1] != BIYOS_OBJSENSE_MIN || priorities[1] != 1 ||
        BIYOS_delobjsp(model, 0, NULL, map) != BIYOS_OK || map[1] != 1 ||
        BIYOS_delobjrg(model, 2, 2, NULL) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_indicators(BIYOS_model *model)
{
    const int variables[2] = {1, 0};
    const int values[2] = {1, 0};
    const int functions[2] = {0, 1};
    const double upper[1] = {4.0};
    const int indices[1] = {1};
    const int continuous = BIYOS_VARKND_CONT;
    int found[2] = {-1, -1};
    int map[2] = {-1, -1};
    BIYOS_index first = -1;
    BIYOS_index indicators = 0;
    if (BIYOS_addind(model, 2, variables, values, functions, NULL, NULL, &first) != BIYOS_OK ||
        first != 0 || BIYOS_setindbndsp(model, 1, indices, NULL, upper) != BIYOS_OK ||
        BIYOS_setindvarrg(model, 1, 2, variables, values) != BIYOS_OK ||
        BIYOS_getnind(model, &indicators) != BIYOS_OK || indicators != 2 ||
        BIYOS_getindrg(model, 0, 2, found, NULL, NULL, NULL, NULL) != BIYOS_OK || found[0] != 1 ||
        found[1] != 1 || BIYOS_setvarkndsp(model, 1, indices, &continuous) != BIYOS_ERR_INUSE ||
        BIYOS_delindsp(model, 0, NULL, map) != BIYOS_OK || map[1] != 1 ||
        BIYOS_delindrg(model, 2, 2, NULL) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_sos(BIYOS_model *model)
{
    const int kinds[2] = {BIYOS_SOSKND_ONE, BIYOS_SOSKND_TWO};
    const BIYOS_offset counts[2] = {2, 1};
    const int variables[3] = {1, 0, 1};
    const int indices[1] = {1};
    int found[2] = {-1, -1};
    BIYOS_offset read[2] = {-1, -1};
    int members[3] = {-1, -1, -1};
    double weights[3] = {0.0, 0.0, 0.0};
    int map[2] = {-1, -1};
    BIYOS_offset needed = -1;
    BIYOS_index first = -1;
    BIYOS_index sos = 0;
    if (BIYOS_addsos(model, 2, kinds, counts, variables, NULL, &first) != BIYOS_OK || first != 0 ||
        BIYOS_getnsos(model, &sos) != BIYOS_OK || sos != 2 ||
        BIYOS_getnsosvarsp(model, 1, indices, &needed) != BIYOS_OK || needed != 1 ||
        BIYOS_getnsosvarrg(model, 0, 2, &needed) != BIYOS_OK || needed != 3)
    {
        return BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_getsosrg(model, 0, 2, 3, found, read, members, weights) != BIYOS_OK ||
        found[1] != BIYOS_SOSKND_TWO || read[1] != 1 || members[1] != 0 ||
        BIYOS_getsossp(model, 1, indices, 1, found, read, members, NULL) != BIYOS_OK ||
        found[0] != BIYOS_SOSKND_TWO || read[0] != 1 || members[0] != 1 ||
        BIYOS_delsossp(model, 0, NULL, map) != BIYOS_OK || map[1] != 1 ||
        BIYOS_delsosrg(model, 2, 2, NULL) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_cones(BIYOS_model *model)
{
    const int kinds[2] = {BIYOS_CONEKND_SOC, BIYOS_CONEKND_POW};
    const int64_t counts[2] = {2, 2};
    const int functions[4] = {1, 0, 0, 1};
    const int64_t prmcnt[2] = {0, 1};
    const double weights[1] = {0.5};
    const int indices[1] = {1};
    int64_t read[2] = {-1, -1};
    int members[4] = {-1, -1, -1, -1};
    int found[2] = {0, 0};
    int map[2] = {-1, -1};
    double weight = 0.0;
    double tolerances[2] = {9.0, 9.0};
    BIYOS_index first = -1;
    BIYOS_index cones = 0;
    int64_t needed = -1;
    if (BIYOS_addcone(model, 2, kinds, counts, functions, prmcnt, weights, &first) != BIYOS_OK ||
        BIYOS_getncone(model, &cones) != BIYOS_OK || first != 0 || cones != 2 ||
        BIYOS_getnconefunrg(model, 0, 2, &needed) != BIYOS_OK || needed != 4 ||
        BIYOS_getconerg(model, 0, 2, 4, found, read, members) != BIYOS_OK ||
        found[1] != BIYOS_CONEKND_POW || read[1] != 2 || members[0] != 1)
    {
        return BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_getnconeprmsp(model, 1, indices, &needed) != BIYOS_OK || needed != 1 ||
        BIYOS_getconeprmsp(model, 1, indices, 1, read, &weight) != BIYOS_OK || read[0] != 1 ||
        memcmp(&weight, weights, sizeof weight) != 0 ||
        BIYOS_getnconefunsp(model, 0, NULL, &needed) != BIYOS_OK ||
        BIYOS_getconesp(model, 0, NULL, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getnconeprmrg(model, 0, 0, &needed) != BIYOS_OK ||
        BIYOS_getconeprmrg(model, 0, 0, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_setconetolsp(model, 1, indices, weights, NULL) != BIYOS_OK ||
        BIYOS_setconetolrg(model, 0, 2, NULL, NULL) != BIYOS_OK ||
        BIYOS_getconetolsp(model, 1, indices, tolerances, tolerances + 1) != BIYOS_OK ||
        BIYOS_getconetolrg(model, 0, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_delconetolsp(model, 1, indices) != BIYOS_OK ||
        BIYOS_delconetolrg(model, 0, 2) != BIYOS_OK ||
        BIYOS_delconesp(model, 0, NULL, map) != BIYOS_OK || map[1] != 1 ||
        BIYOS_delconerg(model, 2, 2, NULL) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_complements(BIYOS_model *model)
{
    const int functions[2] = {0, 1};
    const int multipliers[2] = {1, 1};
    const double lower[1] = {-1.0};
    const double tolerance[1] = {0.5};
    const int indices[1] = {1};
    double found[2] = {9.0, 9.0};
    int read[2] = {-1, -1};
    int map[2] = {-1, -1};
    BIYOS_index first = -1;
    BIYOS_index complements = 0;
    if (BIYOS_addccon(model, 2, functions, multipliers, NULL, NULL, &first) != BIYOS_OK ||
        first != 0 || BIYOS_setcconbndsp(model, 1, indices, lower, NULL) != BIYOS_OK ||
        BIYOS_getnccon(model, &complements) != BIYOS_OK || complements != 2 ||
        BIYOS_getcconbndrg(model, 0, 2, found, NULL) != BIYOS_OK ||
        BIYOS_getcconrg(model, 0, 2, read, NULL, NULL, NULL) != BIYOS_OK || read[0] != 0 ||
        read[1] != 1 || BIYOS_setccontolrg(model, 1, 2, tolerance, NULL) != BIYOS_OK ||
        BIYOS_getccontolsp(model, 1, indices, found, found + 1) != BIYOS_OK ||
        BIYOS_delccontolsp(model, 1, indices) != BIYOS_OK ||
        BIYOS_delccontolrg(model, 0, 2) != BIYOS_OK ||
        BIYOS_delcconsp(model, 0, NULL, map) != BIYOS_OK || map[1] != 1 ||
        BIYOS_delcconrg(model, 2, 2, NULL) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_nodes(BIYOS_model *model)
{
    BIYOS_offset x = -1;
    BIYOS_offset children[2] = {-1, -1};
    const BIYOS_real weights[3] = {0.0, 1.0, 2.0};
    BIYOS_offset sum = -1;
    if (BIYOS_addvarnode(model, 1, &x) != BIYOS_OK ||
        BIYOS_addnode(model, BIYOS_OP_EXP, 1, &x, NULL, &children[0]) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    children[1] = x;
    if (BIYOS_addnode(model, BIYOS_OP_SUM, 2, children, weights, &sum) != BIYOS_OK || x != 0 ||
        children[0] != 1 || sum != 2)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_postfix(BIYOS_model *model)
{
    const BIYOS_offset cnt[2] = {2, 2};
    const BIYOS_int code[4] = {BIYOS_OP_NODE, BIYOS_OP_SIN, BIYOS_OP_VAR, BIYOS_OP_CPOW};
    const BIYOS_offset arg[4] = {2, 1, 0, 1};
    const BIYOS_real val[1] = {3.0};
    BIYOS_offset node[2] = {-1, -1};
    const BIYOS_index idx[1] = {1};
    if (BIYOS_addexpr(model, 2, cnt, code, arg, val, node) != BIYOS_OK || node[0] != 3 ||
        node[1] != 5 || BIYOS_attachexprsp(model, 1, idx, node) != BIYOS_OK ||
        BIYOS_attachexprrg(model, 0, 1, node + 1) != BIYOS_OK ||
        BIYOS_clrfunsp(model, 1, idx) != BIYOS_OK ||
        BIYOS_attachexprsp(model, 1, idx, node) != BIYOS_OK ||
        BIYOS_clrfunrg(model, 0, 1) != BIYOS_OK ||
        BIYOS_attachexprrg(model, 0, 1, node + 1) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static int evaluate(const BIYOS_cbreq *req, BIYOS_real *out, void *data)
{
    out[0] = req->x[0];
    return data == NULL ? 1 : 0;
}

static BIYOS_status use_callbacks(BIYOS_model *model)
{
    const BIYOS_index variables[1] = {0};
    BIYOS_index function = -1;
    BIYOS_index cb = -1;
    BIYOS_index n = -1;
    BIYOS_index covered = -1;
    BIYOS_index extra = -1;
    BIYOS_index map[2] = {-2, -2};
    int tag = 0;
    void *data = NULL;
    if (BIYOS_addfun(model, 1, &function) != BIYOS_OK ||
        BIYOS_addcb(model, 1, &function, BIYOS_DENSE, NULL, &tag, &cb) != BIYOS_OK || cb != 0 ||
        BIYOS_setcbf(model, cb, evaluate) != BIYOS_OK ||
        BIYOS_setcbg(model, cb, 1, &function, variables, evaluate) != BIYOS_OK ||
        BIYOS_setcbh(model, cb, 1, variables, variables, evaluate) != BIYOS_OK ||
        BIYOS_setcbhv(model, cb, evaluate) != BIYOS_OK ||
        BIYOS_getcbdata(model, cb, &data) != BIYOS_OK || data != &tag ||
        BIYOS_getncbfun(model, cb, &n) != BIYOS_OK || n != 1 ||
        BIYOS_getcbfun(model, cb, n, &covered) != BIYOS_OK || covered != function ||
        BIYOS_setcbdata(model, cb, NULL) != BIYOS_OK ||
        BIYOS_getncbvar(model, cb, &n) != BIYOS_OK || n != BIYOS_DENSE ||
        BIYOS_addcb(model, 1, &function, 1, variables, NULL, &extra) != BIYOS_OK ||
        BIYOS_getncbvar(model, extra, &n) != BIYOS_OK || n != 1 ||
        BIYOS_getcbvar(model, extra, n, &covered) != BIYOS_OK || covered != variables[0] ||
        BIYOS_delcbsp(model, 1, &extra, map) != BIYOS_OK || map[0] != 0 || map[1] != -1 ||
        BIYOS_delcbrg(model, 1, 1, NULL) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status read_patterns(BIYOS_model *model)
{
    const BIYOS_index first = 0;
    BIYOS_offset nnz = -1;
    BIYOS_offset cnt[2] = {-1, -1};
    BIYOS_index var[2] = {-1, -1};
    BIYOS_index row[2] = {-1, -1};
    if (BIYOS_getngpatsp(model, 1, &first, &nnz) != BIYOS_OK || nnz != 2 ||
        BIYOS_getngpatrg(model, 0, 1, &nnz) != BIYOS_OK || nnz != 2 ||
        BIYOS_getgpatsp(model, 1, &first, 2, cnt, var) != BIYOS_OK || cnt[0] != 2 || var[1] != 1 ||
        BIYOS_getgpatrg(model, 0, 1, 2, cnt, var) != BIYOS_OK ||
        BIYOS_getnhpatsp(model, 1, &first, &nnz) != BIYOS_OK || nnz != 1 ||
        BIYOS_getnhpatrg(model, 0, 2, &nnz) != BIYOS_OK || nnz != 1 ||
        BIYOS_gethpatsp(model, 1, &first, 1, cnt, row) != BIYOS_OK || row[0] != 1 ||
        BIYOS_gethpatrg(model, 0, 2, 1, cnt, row) != BIYOS_OK || cnt[1] != 0)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status eval_model(BIYOS_model *model)
{
    const BIYOS_real x[2] = {2.0, 3.0};
    const BIYOS_real w[1] = {1.0};
    const BIYOS_real v[2] = {1.0, 1.0};
    const BIYOS_real f_want[1] = {6.0};
    const BIYOS_real g_want[2] = {3.0, 2.0};
    BIYOS_real f[1] = {0.0};
    BIYOS_real g[2] = {0.0, 0.0};
    BIYOS_real h[1] = {0.0};
    BIYOS_real hv[2] = {0.0, 0.0};
    if (BIYOS_evalf(model, x, f) != BIYOS_OK || memcmp(f, f_want, sizeof f) != 0 ||
        BIYOS_evalg(model, x, g) != BIYOS_OK || memcmp(g, g_want, sizeof g) != 0 ||
        BIYOS_evalh(model, x, w, h) != BIYOS_OK || memcmp(h, w, sizeof h) != 0 ||
        BIYOS_evalhv(model, x, w, v, hv) != BIYOS_OK || memcmp(hv, v, sizeof hv) != 0)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_evaluation(BIYOS_env *env)
{
    BIYOS_model *model = NULL;
    const BIYOS_index fun = 0;
    const BIYOS_index var1 = 0;
    const BIYOS_index var2 = 1;
    const BIYOS_real coef = 1.0;
    BIYOS_status status = BIYOS_newmdl(env, &model);
    if (status == BIYOS_OK && (BIYOS_addvar(model, 2, NULL, NULL, NULL, NULL) != BIYOS_OK ||
                               BIYOS_addfun(model, 1, NULL) != BIYOS_OK ||
                               BIYOS_addquadterm(model, 1, &fun, &var1, &var2, &coef) != BIYOS_OK ||
                               read_patterns(model) != BIYOS_OK || eval_model(model) != BIYOS_OK))
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_freemdl(model) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    return status;
}

static BIYOS_status read_result(const BIYOS_result *res)
{
    const BIYOS_index var = 0;
    BIYOS_real obj = 1.0;
    BIYOS_real bnd = 0.0;
    BIYOS_real x = 0.0;
    BIYOS_real z = 1.0;
    if (BIYOS_getrestrm(res) != BIYOS_TRM_LOCAL || BIYOS_getresprim(res) != BIYOS_RES_FEAS ||
        BIYOS_getresdual(res) != BIYOS_RES_FEAS || BIYOS_getresclm(res) != BIYOS_CLM_LOCAL ||
        BIYOS_getresfit(res) != BIYOS_FIT_NONE || BIYOS_getresobj(res, &obj) != BIYOS_OK ||
        fabs(obj) > 1e-6 || BIYOS_getresbnd(res, &bnd) != BIYOS_OK || !isinf(bnd) || bnd > 0.0 ||
        BIYOS_getnresnode(res) != 0 || BIYOS_getresxsp(res, 1, &var, &x) != BIYOS_OK ||
        fabs(x - 1.0) > 1e-6 || BIYOS_getresxrg(res, 0, 1, &x) != BIYOS_OK ||
        BIYOS_getresconmulsp(res, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getresconmulrg(res, 0, 0, NULL) != BIYOS_OK ||
        BIYOS_getresvarmulsp(res, 1, &var, &z) != BIYOS_OK ||
        BIYOS_getresvarmulrg(res, 0, 1, &z) != BIYOS_OK || fabs(z) > 1e-6)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status read_report(const BIYOS_result *res)
{
    BIYOS_int knd = 0;
    BIYOS_int vrd = 0;
    BIYOS_real val = 0.0;
    BIYOS_real scale = 0.0;
    BIYOS_real atol = 0.0;
    BIYOS_real rtol = 0.0;
    BIYOS_real tol = 0.0;
    char name[32] = "";
    size_t len = 0;
    if (BIYOS_getnrestest(res) < 1 ||
        BIYOS_getrestest(res, 0, &knd, &vrd, &val, &scale, &atol, &rtol, &tol) != BIYOS_OK ||
        knd != BIYOS_TESTKND_CONV || vrd != BIYOS_VRD_PASS ||
        BIYOS_getrestestname(res, 0, sizeof name, name, &len) != BIYOS_OK || len != strlen(name))
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_results(BIYOS_env *env)
{
    BIYOS_model *model = NULL;
    BIYOS_result *res = NULL;
    const BIYOS_index fun = 0;
    const BIYOS_index var = 0;
    const BIYOS_real cst = 1.0;
    const BIYOS_real lin = -2.0;
    const BIYOS_real quad = 1.0;
    BIYOS_status status = BIYOS_newmdl(env, &model);
    if (status == BIYOS_OK && (BIYOS_addvar(model, 1, NULL, NULL, NULL, NULL) != BIYOS_OK ||
                               BIYOS_addfun(model, 1, NULL) != BIYOS_OK ||
                               BIYOS_addcstsp(model, 1, &fun, &cst) != BIYOS_OK ||
                               BIYOS_addlinterm(model, 1, &fun, &var, &lin) != BIYOS_OK ||
                               BIYOS_addquadterm(model, 1, &fun, &var, &var, &quad) != BIYOS_OK ||
                               BIYOS_addobj(model, 1, &fun, NULL, NULL, NULL, NULL) != BIYOS_OK ||
                               BIYOS_solve(model, &res) != BIYOS_OK))
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_freemdl(model) != BIYOS_OK || read_result(res) != BIYOS_OK ||
        read_report(res) != BIYOS_OK || BIYOS_freeres(res) != BIYOS_OK ||
        BIYOS_freeres(NULL) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    return status;
}

static int matches(const char *found, const char *wanted)
{
    return found != NULL && strcmp(found, wanted) == 0;
}

static BIYOS_status use_catalog(BIYOS_env *env)
{
    BIYOS_int n = 0;
    BIYOS_int scope = 0;
    const char *name = NULL;
    const char *doc = NULL;
    if (BIYOS_getnopt(env, &n) != BIYOS_OK || n < BIYOS_OPT_SEED ||
        BIYOS_getoptname(env, BIYOS_OPT_SEED, &name) != BIYOS_OK || !matches(name, "seed") ||
        BIYOS_getoptdoc(env, BIYOS_OPT_SEED, &doc) != BIYOS_OK || doc == NULL ||
        BIYOS_getoptscope(env, BIYOS_OPT_THREADS, &scope) != BIYOS_OK ||
        scope != BIYOS_OPTSCOPE_ENV)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_defaults(BIYOS_env *env)
{
    BIYOS_int presolve = 0;
    BIYOS_int seed = -1;
    BIYOS_int lower = -1;
    BIYOS_int upper = 0;
    BIYOS_real maxtime = 0.0;
    BIYOS_real least = BIYOS_INF;
    BIYOS_real most = 0.0;
    const char *repro = NULL;
    if (BIYOS_getoptbooldflt(env, BIYOS_OPT_PRESOLVE, &presolve) != BIYOS_OK || presolve != 1 ||
        BIYOS_getoptintdflt(env, BIYOS_OPT_SEED, &seed) != BIYOS_OK || seed != 0 ||
        BIYOS_getoptdbldflt(env, BIYOS_OPT_MAXTIME, &maxtime) != BIYOS_OK || !isinf(maxtime) ||
        BIYOS_getoptstrdflt(env, BIYOS_OPT_REPRO, &repro) != BIYOS_OK || !matches(repro, "") ||
        BIYOS_getoptintbnd(env, BIYOS_OPT_SEED, &lower, &upper) != BIYOS_OK || lower != 0 ||
        upper != INT32_MAX ||
        BIYOS_getoptdblbnd(env, BIYOS_OPT_MAXTIME, &least, &most) != BIYOS_OK || isinf(least) ||
        !isinf(most))
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_values(BIYOS_env *env)
{
    BIYOS_index n = 0;
    BIYOS_int val[2] = {0, 0};
    BIYOS_mask bit[2] = {0, 0};
    const char *name[2] = {NULL, NULL};
    if (BIYOS_getnoptval(env, BIYOS_OPT_FD, &n) != BIYOS_OK || n != 2 ||
        BIYOS_getoptval(env, BIYOS_OPT_FD, n, val, name) != BIYOS_OK ||
        val[1] != BIYOS_FD_CENTRAL || !matches(name[1], "central") ||
        BIYOS_getoptflg(env, BIYOS_OPT_FD, n, bit, name) != BIYOS_ERR_BADARG || bit[0] != 0)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status set_names(BIYOS_model *model)
{
    const BIYOS_index idx[2] = {1, 0};
    const char *name[2] = {"y", "x"};
    if (BIYOS_setmdlname(model, "header") != BIYOS_OK ||
        BIYOS_setvarnamesp(model, 2, idx, name) != BIYOS_OK ||
        BIYOS_setfunnamesp(model, 1, idx, name) != BIYOS_OK ||
        BIYOS_setconnamesp(model, 2, idx, name) != BIYOS_OK ||
        BIYOS_setobjnamesp(model, 1, idx + 1, name + 1) != BIYOS_OK ||
        BIYOS_setindnamesp(model, 1, idx, name) != BIYOS_OK ||
        BIYOS_setsosnamesp(model, 1, idx, name) != BIYOS_OK ||
        BIYOS_setcconnamesp(model, 1, idx, name) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status get_names(const BIYOS_model *model)
{
    const BIYOS_index first[1] = {0};
    const BIYOS_index both[2] = {1, 0};
    const char *title = NULL;
    const char *variables[2] = {NULL, NULL};
    const char *function = NULL;
    const char *constraint = NULL;
    const char *objective = NULL;
    const char *indicator = NULL;
    const char *sos = NULL;
    const char *complement = NULL;
    if (BIYOS_getmdlname(model, &title) != BIYOS_OK ||
        BIYOS_getvarnamesp(model, 2, both, variables) != BIYOS_OK ||
        BIYOS_getfunnamesp(model, 1, both, &function) != BIYOS_OK ||
        BIYOS_getconnamesp(model, 1, both, &constraint) != BIYOS_OK ||
        BIYOS_getobjnamesp(model, 1, first, &objective) != BIYOS_OK ||
        BIYOS_getindnamesp(model, 1, both, &indicator) != BIYOS_OK ||
        BIYOS_getsosnamesp(model, 1, both, &sos) != BIYOS_OK ||
        BIYOS_getcconnamerg(model, 1, 2, &complement) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    if (!matches(title, "header") || !matches(variables[0], "y") || !matches(variables[1], "x") ||
        !matches(function, "y") || !matches(constraint, "y") || !matches(objective, "x") ||
        !matches(indicator, "y") || !matches(sos, "y") || !matches(complement, "y"))
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status find_names(const BIYOS_model *model)
{
    const char *names[2] = {"y", "x"};
    BIYOS_index variables[2] = {-1, -1};
    BIYOS_index found[6] = {-1, -1, -1, -1, -1, -1};
    if (BIYOS_findvar(model, 2, names, variables) != BIYOS_OK ||
        BIYOS_findfun(model, 1, names, &found[0]) != BIYOS_OK ||
        BIYOS_findcon(model, 1, names + 1, &found[1]) != BIYOS_OK ||
        BIYOS_findobj(model, 1, names + 1, &found[2]) != BIYOS_OK ||
        BIYOS_findind(model, 1, names, &found[3]) != BIYOS_OK ||
        BIYOS_findsos(model, 1, names, &found[4]) != BIYOS_OK ||
        BIYOS_findccon(model, 1, names, &found[5]) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    if (variables[0] != 1 || variables[1] != 0 || found[0] != 1 || found[1] != 0 || found[2] != 0 ||
        found[3] != 1 || found[4] != 1 || found[5] != 1)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status del_names(BIYOS_model *model)
{
    const BIYOS_index idx[1] = {1};
    const char *variable = NULL;
    const char *title = NULL;
    if (BIYOS_delvarnamesp(model, 1, idx) != BIYOS_OK ||
        BIYOS_delfunnamesp(model, 1, idx) != BIYOS_OK ||
        BIYOS_delconnamesp(model, 1, idx) != BIYOS_OK ||
        BIYOS_delobjnamesp(model, 0, NULL) != BIYOS_OK ||
        BIYOS_delindnamesp(model, 1, idx) != BIYOS_OK ||
        BIYOS_delsosnamesp(model, 1, idx) != BIYOS_OK ||
        BIYOS_delcconnamerg(model, 1, 2) != BIYOS_OK || BIYOS_delmdlname(model) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_getvarnamesp(model, 1, idx, &variable) != BIYOS_OK || !matches(variable, "") ||
        BIYOS_getmdlname(model, &title) != BIYOS_OK || !matches(title, ""))
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status name_cones(BIYOS_model *model)
{
    const int indices[1] = {1};
    const char *names[1] = {"k"};
    const char *found = NULL;
    BIYOS_index at = -1;
    if (BIYOS_setconenamesp(model, 1, indices, names) != BIYOS_OK ||
        BIYOS_getconenamerg(model, 1, 2, &found) != BIYOS_OK || !matches(found, "k") ||
        BIYOS_findcone(model, 1, names, &at) != BIYOS_OK || at != 1 ||
        BIYOS_setconenamerg(model, 0, 1, names) != BIYOS_OK ||
        BIYOS_delconenamerg(model, 0, 1) != BIYOS_OK ||
        BIYOS_delconenamesp(model, 1, indices) != BIYOS_OK ||
        BIYOS_getconenamesp(model, 1, indices, &found) != BIYOS_OK || !matches(found, ""))
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_names(BIYOS_model *model)
{
    if (set_names(model) != BIYOS_OK || get_names(model) != BIYOS_OK ||
        find_names(model) != BIYOS_OK || del_names(model) != BIYOS_OK)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_options(BIYOS_model *model)
{
    BIYOS_int value = -1;
    BIYOS_int source = 0;
    BIYOS_real real = 0.0;
    const char *text = NULL;
    BIYOS_mask on = 0;
    BIYOS_mask off = 0;
    if (BIYOS_setmdlboolopt(model, BIYOS_OPT_PRESOLVE, 0) != BIYOS_OK ||
        BIYOS_getmdlboolopt(model, BIYOS_OPT_PRESOLVE, &value) != BIYOS_OK || value != 0 ||
        BIYOS_setmdlintopt(model, BIYOS_OPT_SEED, 5) != BIYOS_OK ||
        BIYOS_getmdlintopt(model, BIYOS_OPT_SEED, &value) != BIYOS_OK || value != 5 ||
        BIYOS_setmdldblopt(model, BIYOS_OPT_MAXTIME, 2.0) != BIYOS_OK ||
        BIYOS_getmdldblopt(model, BIYOS_OPT_MAXTIME, &real) != BIYOS_OK ||
        BIYOS_setmdlstropt(model, BIYOS_OPT_REPRO, "header.txt") != BIYOS_OK ||
        BIYOS_getmdlstropt(model, BIYOS_OPT_REPRO, &text) != BIYOS_OK ||
        !matches(text, "header.txt") ||
        BIYOS_setmdlflgopt(model, BIYOS_OPT_SEED, 0, 0) != BIYOS_ERR_BADARG ||
        BIYOS_getmdlflgopt(model, BIYOS_OPT_SEED, &on, &off) != BIYOS_ERR_BADARG ||
        BIYOS_getmdloptsrc(model, BIYOS_OPT_SEED, &source) != BIYOS_OK ||
        source != BIYOS_OPTSRC_MDL || BIYOS_delmdlopt(model, BIYOS_OPT_SEED) != BIYOS_OK ||
        BIYOS_getmdloptsrc(model, BIYOS_OPT_SEED, &source) != BIYOS_OK ||
        source != BIYOS_OPTSRC_ENV)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_hooks(BIYOS_model *model)
{
    int errors = 0;
    BIYOS_index id = 0;
    const int lowest = BIYOS_EVTLVL_DBG;
    if (BIYOS_addmdlhook(model, count, &errors, BIYOS_EVTKND_MSG, lowest, &id) != BIYOS_OK ||
        id != 1 || BIYOS_getnvar(model, NULL) != BIYOS_ERR_BADARG ||
        BIYOS_delmdlhook(model, id) != BIYOS_OK || errors != 1)
    {
        return BIYOS_ERR_INTERNAL;
    }
    return BIYOS_OK;
}

static BIYOS_status use_copy(BIYOS_env *env, BIYOS_model *model)
{
    BIYOS_model *copy = NULL;
    BIYOS_index constraints = 0;
    BIYOS_int same = 0;
    BIYOS_status status = BIYOS_copymdl(model, env, &copy);
    if (status == BIYOS_OK && (BIYOS_getncon(copy, &constraints) != BIYOS_OK || constraints != 2 ||
                               BIYOS_cmpmdl(model, copy, &same) != BIYOS_OK || same != 1))
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_freemdl(copy) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    return status;
}

static BIYOS_status use_readers(BIYOS_env *env, const BIYOS_model *model)
{
    BIYOS_model *copy = NULL;
    BIYOS_index count = -1;
    BIYOS_offset needed = -1;
    BIYOS_status status = BIYOS_OK;
    if (BIYOS_getnvar(model, &count) != BIYOS_OK ||
        BIYOS_getvarrg(model, 0, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getvarbndsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getvarkndsp(model, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getvartolsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getvartolrg(model, 0, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getvarstartsp(model, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getvarstartrg(model, 0, 0, NULL) != BIYOS_OK ||
        BIYOS_getvarmulstartsp(model, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getvarmulstartrg(model, 0, 0, NULL) != BIYOS_OK ||
        BIYOS_getnfun(model, &count) != BIYOS_OK || BIYOS_getcstrg(model, 0, 0, NULL) != BIYOS_OK ||
        BIYOS_getnrlintermrg(model, 0, 0, &needed) != BIYOS_OK ||
        BIYOS_getrlintermsp(model, 0, NULL, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getrlintermrg(model, 0, 0, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getnclintermsp(model, 0, NULL, &needed) != BIYOS_OK ||
        BIYOS_getclintermsp(model, 0, NULL, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getclintermrg(model, 0, 0, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getnquadtermsp(model, 0, NULL, &needed) != BIYOS_OK ||
        BIYOS_getnquadtermrg(model, 0, 0, &needed) != BIYOS_OK ||
        BIYOS_getquadtermsp(model, 0, NULL, 0, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getquadtermrg(model, 0, 0, 0, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getnexprsp(model, 0, NULL, &needed, &needed) != BIYOS_OK ||
        BIYOS_getnexprrg(model, 0, 0, &needed, &needed) != BIYOS_OK ||
        BIYOS_getexprsp(model, 0, NULL, 0, 0, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getexprrg(model, 0, 0, 0, 0, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getncon(model, &count) != BIYOS_OK ||
        BIYOS_getconrg(model, 0, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getconbndsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getcontolsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getcontolrg(model, 0, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getconmulstartsp(model, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getconmulstartrg(model, 0, 0, NULL) != BIYOS_OK ||
        BIYOS_getnobj(model, &count) != BIYOS_OK ||
        BIYOS_getobjrg(model, 0, 0, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getobjsensesp(model, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getobjpriosp(model, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getobjcoefsp(model, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getobjtolsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getnind(model, &count) != BIYOS_OK ||
        BIYOS_getindsp(model, 0, NULL, NULL, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getindrg(model, 0, 0, NULL, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getindbndsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getindbndrg(model, 0, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getindvarsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getindvarrg(model, 0, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getnccon(model, &count) != BIYOS_OK ||
        BIYOS_getcconsp(model, 0, NULL, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getcconrg(model, 0, 0, NULL, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getcconbndsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getcconbndrg(model, 0, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_getccontolsp(model, 0, NULL, NULL, NULL) != BIYOS_OK ||
        BIYOS_getccontolrg(model, 0, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_copymdl(model, env, &copy) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_freemdl(copy) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    return status;
}

static int no_error(const BIYOS_env *env)
{
    BIYOS_error error = {.size = sizeof error};
    return BIYOS_lasterror(env, &error) == BIYOS_OK && error.status == BIYOS_OK &&
           error.mdl == NULL && error.msg[0] == '\0';
}

int main(void)
{
    BIYOS_status status = BIYOS_OK;
    BIYOS_env *env = NULL;
    BIYOS_model *model = NULL;
    BIYOS_int major = -1;
    BIYOS_int minor = -1;
    BIYOS_int patch = -1;
    BIYOS_int seed = -1;
    BIYOS_int kind = 0;
    int lowest = BIYOS_EVTLVL_DBG;
    int errors = 0;
    BIYOS_index id = 0;
    const int kinds[2] = {BIYOS_VARKND_CONT, BIYOS_VARKND_BIN};
    const double lower[2] = {-1.0, 0.0};
    const double upper[2] = {1.0, 1.0};
    const int indices[1] = {0};
    int found[2] = {0, 0};
    double tolerances[2] = {9.0, 9.0};
    BIYOS_index first = -1;
    BIYOS_index variables = 0;
    BIYOS_version(&major, &minor, &patch);
    if (major < 0 || minor < 0 || patch < 0)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (!isinf(BIYOS_INF) || BIYOS_INF < 0)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_newenv(&env) != BIYOS_OK || !no_error(env))
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_setenvintopt(env, BIYOS_OPT_SEED, 3) != BIYOS_OK ||
        BIYOS_getenvintopt(env, BIYOS_OPT_SEED, &seed) != BIYOS_OK || seed != 3)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_getoptknd(env, BIYOS_OPT_SEED, &kind) != BIYOS_OK || kind != BIYOS_OPTKND_INT ||
        use_catalog(env) != BIYOS_OK || use_defaults(env) != BIYOS_OK ||
        use_values(env) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_addenvhook(env, count, &errors, BIYOS_EVTKND_MSG, lowest, &id) != BIYOS_OK ||
        BIYOS_setenvintopt(env, BIYOS_OPT_SEED, -1) != BIYOS_ERR_BADARG ||
        BIYOS_delenvhook(env, id) != BIYOS_OK || errors != 1)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_newmdl(env, &model) != BIYOS_OK ||
        BIYOS_addvar(model, 2, kinds, lower, upper, &first) != BIYOS_OK || first != 0 ||
        BIYOS_setvarbndsp(model, 1, indices, lower + 1, NULL) != BIYOS_OK ||
        BIYOS_setvarkndsp(model, 1, indices, kinds + 1) != BIYOS_OK ||
        BIYOS_getvarkndsp(model, 1, indices, found + 1) != BIYOS_OK ||
        found[1] != BIYOS_VARKND_BIN || BIYOS_getnvar(model, &variables) != BIYOS_OK ||
        variables != 2 || BIYOS_getvarrg(model, 0, 2, found, NULL, NULL) != BIYOS_OK ||
        found[0] != BIYOS_VARKND_BIN || found[1] != BIYOS_VARKND_BIN)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_setvartolsp(model, 1, indices, upper, NULL) != BIYOS_OK ||
        BIYOS_setvartolrg(model, 0, 2, NULL, upper) != BIYOS_OK ||
        BIYOS_getvartolsp(model, 1, indices, tolerances, NULL) != BIYOS_OK ||
        BIYOS_getvartolrg(model, 0, 2, NULL, tolerances) != BIYOS_OK ||
        BIYOS_delvartolsp(model, 1, indices) != BIYOS_OK ||
        BIYOS_delvartolrg(model, 0, 2) != BIYOS_OK ||
        BIYOS_setvarstartsp(model, 1, indices, upper) != BIYOS_OK ||
        BIYOS_setvarstartrg(model, 0, 2, upper) != BIYOS_OK ||
        BIYOS_getvarstartsp(model, 1, indices, tolerances) != BIYOS_OK ||
        BIYOS_getvarstartrg(model, 0, 2, tolerances) != BIYOS_OK ||
        BIYOS_delvarstartsp(model, 1, indices) != BIYOS_OK ||
        BIYOS_delvarstartrg(model, 0, 2) != BIYOS_OK ||
        BIYOS_setvarmulstartsp(model, 1, indices, upper) != BIYOS_OK ||
        BIYOS_setvarmulstartrg(model, 0, 2, upper) != BIYOS_OK ||
        BIYOS_getvarmulstartsp(model, 1, indices, tolerances) != BIYOS_OK ||
        BIYOS_getvarmulstartrg(model, 0, 2, tolerances) != BIYOS_OK ||
        BIYOS_delvarmulstartsp(model, 1, indices) != BIYOS_OK ||
        BIYOS_delvarmulstartrg(model, 0, 2) != BIYOS_OK ||
        BIYOS_delvarsp(model, 0, NULL, NULL) != BIYOS_OK ||
        BIYOS_delvarrg(model, 2, 2, NULL) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (use_functions(model) != BIYOS_OK || use_linear(model) != BIYOS_OK ||
        use_quadratic(model) != BIYOS_OK || use_nodes(model) != BIYOS_OK ||
        use_postfix(model) != BIYOS_OK || use_constraints(model) != BIYOS_OK ||
        use_objectives(model) != BIYOS_OK || use_indicators(model) != BIYOS_OK ||
        use_sos(model) != BIYOS_OK || use_complements(model) != BIYOS_OK ||
        use_names(model) != BIYOS_OK || use_options(model) != BIYOS_OK ||
        use_hooks(model) != BIYOS_OK || use_callbacks(model) != BIYOS_OK ||
        use_copy(env, model) != BIYOS_OK || use_readers(env, model) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (use_cones(model) != BIYOS_OK || name_cones(model) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_delenvopt(env, BIYOS_OPT_SEED) != BIYOS_OK ||
        BIYOS_getenvintopt(env, BIYOS_OPT_SEED, &seed) != BIYOS_OK || seed != 0)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (use_evaluation(env) != BIYOS_OK || use_results(env) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_freeenv(env) == BIYOS_OK || BIYOS_freemdl(model) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    if (BIYOS_freeenv(env) != BIYOS_OK)
    {
        status = BIYOS_ERR_INTERNAL;
    }
    return status == BIYOS_OK ? 0 : 1;
}
