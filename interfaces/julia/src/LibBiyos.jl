"""
Bindings to `biyos.h`: one function per entry point under its C name, one
constant per macro.
"""
module LibBiyos

using ..Biyos: libbiyos

const BIYOS_status = Cint
const BIYOS_index = Int32
const BIYOS_int = Int32
const BIYOS_offset = Int64
const BIYOS_real = Cdouble
const BIYOS_mask = UInt64
const BIYOS_env = Cvoid
const BIYOS_event = Cvoid
const BIYOS_model = Cvoid
const BIYOS_result = Cvoid
const BIYOS_hook = Ptr{Cvoid}
const BIYOS_cbf = Ptr{Cvoid}
const BIYOS_cbg = Ptr{Cvoid}
const BIYOS_cbh = Ptr{Cvoid}
const BIYOS_cbhv = Ptr{Cvoid}

struct BIYOS_error
    size::Csize_t
    status::BIYOS_status
    mdl::Ptr{BIYOS_model}
    msg::Cstring
end

struct BIYOS_cbreq
    size::Csize_t
    mdl::Ptr{BIYOS_model}
    cb::BIYOS_index
    thread::BIYOS_index
    x::Ptr{BIYOS_real}
    w::Ptr{BIYOS_real}
    v::Ptr{BIYOS_real}
end

struct BIYOS_ldlrep
    size::Csize_t
    zeroidx::Ptr{BIYOS_index}
    clm::BIYOS_int
    npos::BIYOS_index
    nneg::BIYOS_index
    nzero::BIYOS_index
    rank::BIYOS_index
    npert::BIYOS_index
    ndelay::BIYOS_index
end

struct BIYOS_ldl
    size::Csize_t
    analyse::Ptr{Cvoid}
    factor::Ptr{Cvoid}
    solve::Ptr{Cvoid}
    newinst::Ptr{Cvoid}
    freeinst::Ptr{Cvoid}
    getflg::Ptr{Cvoid}
    improve::Ptr{Cvoid}
end

const BIYOS_INF = Inf
const BIYOS_DENSE = -1
const BIYOS_OK = 0
const BIYOS_ERR_BADARG = -100
const BIYOS_ERR_BADFILE = -200
const BIYOS_ERR_NOTSUP = -201
const BIYOS_ERR_BUSY = -202
const BIYOS_ERR_INUSE = -203
const BIYOS_ERR_CALLBACK = -300
const BIYOS_ERR_BRICK = -301
const BIYOS_ERR_NOMEMORY = -400
const BIYOS_ERR_FILEIO = -401
const BIYOS_ERR_INTERNAL = -500
const BIYOS_OPT_SEED = 1
const BIYOS_OPT_MAXTIME = 2
const BIYOS_OPT_CHK = 3
const BIYOS_OPT_PRESOLVE = 4
const BIYOS_OPT_REPRO = 5
const BIYOS_OPT_FEASTOLABS = 6
const BIYOS_OPT_FEASTOLREL = 7
const BIYOS_OPT_INTTOL = 8
const BIYOS_OPT_ZEROTOL = 9
const BIYOS_OPT_MAXCPUTIME = 10
const BIYOS_OPT_THREADS = 11
const BIYOS_OPT_CMPTOLABS = 12
const BIYOS_OPT_CMPTOLREL = 13
const BIYOS_OPT_LAORDER = 14
const BIYOS_OPT_LASCALE = 15
const BIYOS_OPT_LARUIZSWEEPS = 16
const BIYOS_OPT_LARUIZTOL = 17
const BIYOS_OPT_LALDL = 18
const BIYOS_OPT_LAPIVTOL = 19
const BIYOS_OPT_LAPIVZERO = 20
const BIYOS_OPT_LAQDDELTA = 21
const BIYOS_OPT_LAKERNEL = 22
const BIYOS_OPT_LAREFINE = 23
const BIYOS_OPT_LAREFINETOL = 24
const BIYOS_OPT_LAREFINERATIO = 25
const BIYOS_OPT_LAREFINECAP = 26
const BIYOS_OPT_FD = 27
const BIYOS_OPT_FDNOISE = 28
const BIYOS_OPT_STOPPING = 29
const BIYOS_OPT_STATTOLABS = 30
const BIYOS_OPT_STATTOLREL = 31
const BIYOS_OPT_COMPLTOLABS = 32
const BIYOS_OPT_COMPLTOLREL = 33
const BIYOS_OPT_MAXITER = 34
const BIYOS_OPT_IPMKKT = 35
const BIYOS_OPT_IPMCORRECT = 36
const BIYOS_OPT_IPMBARRIER = 37
const BIYOS_OPT_IPMSTEP = 38
const BIYOS_OPT_IPMGLOBALIZE = 39
const BIYOS_OPT_IPMSTART = 40
const BIYOS_OPT_IPMHESSIAN = 41
const BIYOS_OPT_GAPTOLABS = 42
const BIYOS_OPT_GAPTOLREL = 43
const BIYOS_OPT_IPMBARPOWER = 44
const BIYOS_OPT_IPMBARLOW = 45
const BIYOS_OPT_IPMBARHIGH = 46
const BIYOS_OPT_IPMBARMODE = 47
const BIYOS_OPT_IPMBARRATIO = 48
const BIYOS_OPT_IPMBARWIN = 49
const BIYOS_OPT_IPMBARFALL = 50
const BIYOS_OPT_IPMBARGUARD = 51
const BIYOS_OPT_IPMRESTORE = 52
const BIYOS_OPT_IPMKKTDENSE = 53
const BIYOS_OPT_PREFIXED = 54
const BIYOS_OPT_PREEMPTY = 55
const BIYOS_OPT_PRESINGLE = 56
const BIYOS_OPT_NODESEL = 57
const BIYOS_OPT_OPTGAPABS = 58
const BIYOS_OPT_OPTGAPREL = 59
const BIYOS_OPT_MAXNODES = 60
const BIYOS_OPT_BRANCHRULE = 61
const BIYOS_OPT_IPMPAIRS = 62
const BIYOS_OPT_PREDUP = 63
const BIYOS_OPT_PROPPASSES = 64
const BIYOS_OPT_PROPTIGHTEN = 65
const BIYOS_OPT_PREFREE = 66
const BIYOS_CHK_NONE = 1
const BIYOS_CHK_CHEAP = 2
const BIYOS_CHK_FULL = 3
const BIYOS_FD_FORWARD = 1
const BIYOS_FD_CENTRAL = 2
const BIYOS_STOP_AUTO = 1
const BIYOS_STOP_KKT = 2
const BIYOS_STOP_GAP = 3
const BIYOS_BARMODE_ADAPTIVE = 1
const BIYOS_BARMODE_FREE = 2
const BIYOS_OPTKND_BOOL = 1
const BIYOS_OPTKND_INT = 2
const BIYOS_OPTKND_DBL = 3
const BIYOS_OPTKND_STR = 4
const BIYOS_OPTKND_ENUM = 5
const BIYOS_OPTKND_FLG = 6
const BIYOS_OPTSRC_MDL = 1
const BIYOS_OPTSRC_ENV = 2
const BIYOS_OPTSRC_DFLT = 3
const BIYOS_OPTSCOPE_MDL = 1
const BIYOS_OPTSCOPE_ENV = 2
const BIYOS_EVTKND_MSG = 1
const BIYOS_EVTKND_INV = 2
const BIYOS_EVTKND_SPAN = 3
const BIYOS_EVTKND_ITER = 4
const BIYOS_EVTKND_NODE = 5
const BIYOS_EVTKND_SOL = 6
const BIYOS_EVTLVL_DBG = 1
const BIYOS_EVTLVL_INFO = 2
const BIYOS_EVTLVL_WARN = 3
const BIYOS_EVTLVL_ERR = 4
const BIYOS_VARKND_CONT = 1
const BIYOS_VARKND_BIN = 2
const BIYOS_VARKND_INT = 3
const BIYOS_VARKND_SEMICONT = 4
const BIYOS_VARKND_SEMIINT = 5
const BIYOS_OBJSENSE_MIN = 1
const BIYOS_OBJSENSE_MAX = 2
const BIYOS_SOSKND_ONE = 1
const BIYOS_SOSKND_TWO = 2
const BIYOS_CONEKND_NONNEG = 1
const BIYOS_CONEKND_SOC = 2
const BIYOS_CONEKND_RSOC = 3
const BIYOS_CONEKND_EXP = 4
const BIYOS_CONEKND_DEXP = 5
const BIYOS_CONEKND_POW = 6
const BIYOS_CONEKND_DPOW = 7
const BIYOS_CONEKND_PSD = 8
const BIYOS_FILEFMT_MPS = 1
const BIYOS_FILEFMT_FIXMPS = 2
const BIYOS_FILEFMT_NL = 3
const BIYOS_FILEFMT_BYS = 4
const BIYOS_FILEFMT_CBF = 5
const BIYOS_OP_CONST = 1
const BIYOS_OP_VAR = 2
const BIYOS_OP_SUM = 3
const BIYOS_OP_PROD = 4
const BIYOS_OP_NEG = 5
const BIYOS_OP_DIV = 6
const BIYOS_OP_CPOW = 7
const BIYOS_OP_POW = 8
const BIYOS_OP_EXP = 9
const BIYOS_OP_LOG = 10
const BIYOS_OP_SQRT = 11
const BIYOS_OP_SIN = 12
const BIYOS_OP_COS = 13
const BIYOS_OP_TAN = 14
const BIYOS_OP_ABS = 15
const BIYOS_OP_MAX = 16
const BIYOS_OP_MIN = 17
const BIYOS_OP_ASIN = 18
const BIYOS_OP_ACOS = 19
const BIYOS_OP_ATAN = 20
const BIYOS_OP_SINH = 21
const BIYOS_OP_COSH = 22
const BIYOS_OP_TANH = 23
const BIYOS_OP_ASINH = 24
const BIYOS_OP_ACOSH = 25
const BIYOS_OP_ATANH = 26
const BIYOS_OP_ENT = 27
const BIYOS_OP_SPOW = 28
const BIYOS_OP_ERF = 29
const BIYOS_OP_NODE = 30
const BIYOS_OP_PWL = 31
const BIYOS_OP_KEEP = 32
const BIYOS_OP_REF = 33
const BIYOS_OP_ATAN2 = 34
const BIYOS_OP_LE = 35
const BIYOS_OP_GE = 36
const BIYOS_OP_EQ = 37
const BIYOS_OP_LT = 38
const BIYOS_OP_GT = 39
const BIYOS_OP_NE = 40
const BIYOS_OP_AND = 41
const BIYOS_OP_OR = 42
const BIYOS_OP_NOT = 43
const BIYOS_OP_IF = 44
const BIYOS_TRM_NONE = 0
const BIYOS_TRM_OPTIMAL = 101
const BIYOS_TRM_LOCAL = 102
const BIYOS_TRM_NEARLOCAL = 103
const BIYOS_TRM_ITERLIM = 201
const BIYOS_TRM_TIMELIM = 202
const BIYOS_TRM_CPULIM = 203
const BIYOS_TRM_EVALLIM = 204
const BIYOS_TRM_STOP = 205
const BIYOS_TRM_NODELIM = 206
const BIYOS_TRM_INFEAS = 301
const BIYOS_TRM_LOCINFEAS = 302
const BIYOS_TRM_UNBND = 303
const BIYOS_TRM_SLOW = 401
const BIYOS_TRM_NUMERIC = 402
const BIYOS_RES_NONE = 0
const BIYOS_RES_FEAS = 1
const BIYOS_RES_NEARFEAS = 2
const BIYOS_RES_INFEAS = 3
const BIYOS_RES_CER = 4
const BIYOS_RES_NEARCER = 5
const BIYOS_RES_UNKNOWN = 6
const BIYOS_CLM_NONE = 0
const BIYOS_CLM_LOCAL = 1
const BIYOS_CLM_GLOBAL = 2
const BIYOS_FIT_NONE = 0
const BIYOS_FIT_EXACT = 1
const BIYOS_FIT_TOL = 2
const BIYOS_TESTKND_CONV = 1
const BIYOS_TESTKND_LIM = 2
const BIYOS_TESTKND_DET = 3
const BIYOS_VRD_PASS = 1
const BIYOS_VRD_FAIL = 2
const BIYOS_VRD_SKIP = 3
const BIYOS_LDLFLG_INRT = UInt64(1) << 0
const BIYOS_LDLFLG_REENT = UInt64(1) << 1
const BIYOS_LDLFLG_DET = UInt64(1) << 2
const BIYOS_LDLFLG_INVAR = UInt64(1) << 3
const BIYOS_LDLFLG_QDEF = UInt64(1) << 4
const BIYOS_LDLCLM_NONE = 0
const BIYOS_LDLCLM_EXACT = 1
const BIYOS_LDLCLM_NEAR = 2

function BIYOS_version(major, minor, patch)
    return ccall(
        (:BIYOS_version, libbiyos),
        Cvoid,
        (Ptr{BIYOS_int}, Ptr{BIYOS_int}, Ptr{BIYOS_int}),
        major,
        minor,
        patch,
    )
end

function BIYOS_newenv(env)
    return ccall(
        (:BIYOS_newenv, libbiyos),
        BIYOS_status,
        (Ptr{Ptr{BIYOS_env}},),
        env,
    )
end

function BIYOS_freeenv(env)
    return ccall(
        (:BIYOS_freeenv, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env},),
        env,
    )
end

function BIYOS_lasterror(env, err)
    return ccall(
        (:BIYOS_lasterror, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Ptr{BIYOS_error}),
        env,
        err,
    )
end

function BIYOS_interrupt(env)
    return ccall(
        (:BIYOS_interrupt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env},),
        env,
    )
end

function BIYOS_getnopt(env, n)
    return ccall(
        (:BIYOS_getnopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Ptr{BIYOS_int}),
        env,
        n,
    )
end

function BIYOS_getoptid(env, name, opt)
    return ccall(
        (:BIYOS_getoptid, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Cstring, Ptr{BIYOS_int}),
        env,
        name,
        opt,
    )
end

function BIYOS_getoptname(env, opt, name)
    return ccall(
        (:BIYOS_getoptname, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{Cstring}),
        env,
        opt,
        name,
    )
end

function BIYOS_getoptdoc(env, opt, doc)
    return ccall(
        (:BIYOS_getoptdoc, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{Cstring}),
        env,
        opt,
        doc,
    )
end

function BIYOS_getoptknd(env, opt, knd)
    return ccall(
        (:BIYOS_getoptknd, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}),
        env,
        opt,
        knd,
    )
end

function BIYOS_getoptscope(env, opt, scope)
    return ccall(
        (:BIYOS_getoptscope, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}),
        env,
        opt,
        scope,
    )
end

function BIYOS_getoptver(env, opt, since, deprecated, retired)
    return ccall(
        (:BIYOS_getoptver, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}, Ptr{BIYOS_int}, Ptr{BIYOS_int}),
        env,
        opt,
        since,
        deprecated,
        retired,
    )
end

function BIYOS_getoptrepl(env, opt, repl)
    return ccall(
        (:BIYOS_getoptrepl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}),
        env,
        opt,
        repl,
    )
end

function BIYOS_getoptbooldflt(env, opt, val)
    return ccall(
        (:BIYOS_getoptbooldflt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}),
        env,
        opt,
        val,
    )
end

function BIYOS_getoptintdflt(env, opt, val)
    return ccall(
        (:BIYOS_getoptintdflt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}),
        env,
        opt,
        val,
    )
end

function BIYOS_getoptdbldflt(env, opt, val)
    return ccall(
        (:BIYOS_getoptdbldflt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_real}),
        env,
        opt,
        val,
    )
end

function BIYOS_getoptstrdflt(env, opt, val)
    return ccall(
        (:BIYOS_getoptstrdflt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{Cstring}),
        env,
        opt,
        val,
    )
end

function BIYOS_getoptflgdflt(env, opt, on, off)
    return ccall(
        (:BIYOS_getoptflgdflt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_mask}, Ptr{BIYOS_mask}),
        env,
        opt,
        on,
        off,
    )
end

function BIYOS_getoptintbnd(env, opt, lb, ub)
    return ccall(
        (:BIYOS_getoptintbnd, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}, Ptr{BIYOS_int}),
        env,
        opt,
        lb,
        ub,
    )
end

function BIYOS_getoptdblbnd(env, opt, lb, ub)
    return ccall(
        (:BIYOS_getoptdblbnd, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        env,
        opt,
        lb,
        ub,
    )
end

function BIYOS_getnoptval(env, opt, n)
    return ccall(
        (:BIYOS_getnoptval, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_index}),
        env,
        opt,
        n,
    )
end

function BIYOS_getoptval(env, opt, cap, val, name)
    return ccall(
        (:BIYOS_getoptval, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, BIYOS_index, Ptr{BIYOS_int}, Ptr{Cstring}),
        env,
        opt,
        cap,
        val,
        name,
    )
end

function BIYOS_getoptflg(env, opt, cap, bit, name)
    return ccall(
        (:BIYOS_getoptflg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, BIYOS_index, Ptr{BIYOS_mask}, Ptr{Cstring}),
        env,
        opt,
        cap,
        bit,
        name,
    )
end

function BIYOS_setenvboolopt(env, opt, val)
    return ccall(
        (:BIYOS_setenvboolopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, BIYOS_int),
        env,
        opt,
        val,
    )
end

function BIYOS_setenvintopt(env, opt, val)
    return ccall(
        (:BIYOS_setenvintopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, BIYOS_int),
        env,
        opt,
        val,
    )
end

function BIYOS_setenvdblopt(env, opt, val)
    return ccall(
        (:BIYOS_setenvdblopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, BIYOS_real),
        env,
        opt,
        val,
    )
end

function BIYOS_setenvstropt(env, opt, val)
    return ccall(
        (:BIYOS_setenvstropt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Cstring),
        env,
        opt,
        val,
    )
end

function BIYOS_setenvflgopt(env, opt, on, off)
    return ccall(
        (:BIYOS_setenvflgopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, BIYOS_mask, BIYOS_mask),
        env,
        opt,
        on,
        off,
    )
end

function BIYOS_getenvboolopt(env, opt, val)
    return ccall(
        (:BIYOS_getenvboolopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}),
        env,
        opt,
        val,
    )
end

function BIYOS_getenvintopt(env, opt, val)
    return ccall(
        (:BIYOS_getenvintopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_int}),
        env,
        opt,
        val,
    )
end

function BIYOS_getenvdblopt(env, opt, val)
    return ccall(
        (:BIYOS_getenvdblopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_real}),
        env,
        opt,
        val,
    )
end

function BIYOS_getenvstropt(env, opt, val)
    return ccall(
        (:BIYOS_getenvstropt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{Cstring}),
        env,
        opt,
        val,
    )
end

function BIYOS_getenvflgopt(env, opt, on, off)
    return ccall(
        (:BIYOS_getenvflgopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int, Ptr{BIYOS_mask}, Ptr{BIYOS_mask}),
        env,
        opt,
        on,
        off,
    )
end

function BIYOS_setmdlboolopt(mdl, opt, val)
    return ccall(
        (:BIYOS_setmdlboolopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, BIYOS_int),
        mdl,
        opt,
        val,
    )
end

function BIYOS_setmdlintopt(mdl, opt, val)
    return ccall(
        (:BIYOS_setmdlintopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, BIYOS_int),
        mdl,
        opt,
        val,
    )
end

function BIYOS_setmdldblopt(mdl, opt, val)
    return ccall(
        (:BIYOS_setmdldblopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, BIYOS_real),
        mdl,
        opt,
        val,
    )
end

function BIYOS_setmdlstropt(mdl, opt, val)
    return ccall(
        (:BIYOS_setmdlstropt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, Cstring),
        mdl,
        opt,
        val,
    )
end

function BIYOS_setmdlflgopt(mdl, opt, on, off)
    return ccall(
        (:BIYOS_setmdlflgopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, BIYOS_mask, BIYOS_mask),
        mdl,
        opt,
        on,
        off,
    )
end

function BIYOS_getmdlboolopt(mdl, opt, val)
    return ccall(
        (:BIYOS_getmdlboolopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, Ptr{BIYOS_int}),
        mdl,
        opt,
        val,
    )
end

function BIYOS_getmdlintopt(mdl, opt, val)
    return ccall(
        (:BIYOS_getmdlintopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, Ptr{BIYOS_int}),
        mdl,
        opt,
        val,
    )
end

function BIYOS_getmdldblopt(mdl, opt, val)
    return ccall(
        (:BIYOS_getmdldblopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, Ptr{BIYOS_real}),
        mdl,
        opt,
        val,
    )
end

function BIYOS_getmdlstropt(mdl, opt, val)
    return ccall(
        (:BIYOS_getmdlstropt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, Ptr{Cstring}),
        mdl,
        opt,
        val,
    )
end

function BIYOS_getmdlflgopt(mdl, opt, on, off)
    return ccall(
        (:BIYOS_getmdlflgopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, Ptr{BIYOS_mask}, Ptr{BIYOS_mask}),
        mdl,
        opt,
        on,
        off,
    )
end

function BIYOS_delenvopt(env, opt)
    return ccall(
        (:BIYOS_delenvopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_int),
        env,
        opt,
    )
end

function BIYOS_delmdlopt(mdl, opt)
    return ccall(
        (:BIYOS_delmdlopt, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int),
        mdl,
        opt,
    )
end

function BIYOS_getmdloptsrc(mdl, opt, src)
    return ccall(
        (:BIYOS_getmdloptsrc, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, Ptr{BIYOS_int}),
        mdl,
        opt,
        src,
    )
end

function BIYOS_addenvhook(env, hk, data, knd, lvl, idx)
    return ccall(
        (:BIYOS_addenvhook, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_hook, Ptr{Cvoid}, BIYOS_int, BIYOS_int, Ptr{BIYOS_index}),
        env,
        hk,
        data,
        knd,
        lvl,
        idx,
    )
end

function BIYOS_delenvhook(env, idx)
    return ccall(
        (:BIYOS_delenvhook, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, BIYOS_index),
        env,
        idx,
    )
end

function BIYOS_addmdlhook(mdl, hk, data, knd, lvl, idx)
    return ccall(
        (:BIYOS_addmdlhook, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_hook, Ptr{Cvoid}, BIYOS_int, BIYOS_int, Ptr{BIYOS_index}),
        mdl,
        hk,
        data,
        knd,
        lvl,
        idx,
    )
end

function BIYOS_delmdlhook(mdl, idx)
    return ccall(
        (:BIYOS_delmdlhook, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index),
        mdl,
        idx,
    )
end

function BIYOS_getevtknd(evt)
    return ccall(
        (:BIYOS_getevtknd, libbiyos),
        BIYOS_int,
        (Ptr{BIYOS_event},),
        evt,
    )
end

function BIYOS_getevtlvl(evt)
    return ccall(
        (:BIYOS_getevtlvl, libbiyos),
        BIYOS_int,
        (Ptr{BIYOS_event},),
        evt,
    )
end

function BIYOS_getevtmod(evt)
    return ccall(
        (:BIYOS_getevtmod, libbiyos),
        Cstring,
        (Ptr{BIYOS_event},),
        evt,
    )
end

function BIYOS_getevttext(evt)
    return ccall(
        (:BIYOS_getevttext, libbiyos),
        Cstring,
        (Ptr{BIYOS_event},),
        evt,
    )
end

function BIYOS_getnevtfld(evt)
    return ccall(
        (:BIYOS_getnevtfld, libbiyos),
        BIYOS_index,
        (Ptr{BIYOS_event},),
        evt,
    )
end

function BIYOS_getevtfldname(evt, fld)
    return ccall(
        (:BIYOS_getevtfldname, libbiyos),
        Cstring,
        (Ptr{BIYOS_event}, BIYOS_index),
        evt,
        fld,
    )
end

function BIYOS_getevtfldval(evt, fld)
    return ccall(
        (:BIYOS_getevtfldval, libbiyos),
        Cstring,
        (Ptr{BIYOS_event}, BIYOS_index),
        evt,
        fld,
    )
end

function BIYOS_getevtmdl(evt)
    return ccall(
        (:BIYOS_getevtmdl, libbiyos),
        Ptr{BIYOS_model},
        (Ptr{BIYOS_event},),
        evt,
    )
end

function BIYOS_fmttext(evt, cap, buf, len)
    return ccall(
        (:BIYOS_fmttext, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_event}, Csize_t, Ptr{Cchar}, Ptr{Csize_t}),
        evt,
        cap,
        buf,
        len,
    )
end

function BIYOS_fmtjson(evt, cap, buf, len)
    return ccall(
        (:BIYOS_fmtjson, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_event}, Csize_t, Ptr{Cchar}, Ptr{Csize_t}),
        evt,
        cap,
        buf,
        len,
    )
end

function BIYOS_newmdl(env, mdl)
    return ccall(
        (:BIYOS_newmdl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Ptr{Ptr{BIYOS_model}}),
        env,
        mdl,
    )
end

function BIYOS_copymdl(mdl, env, copy)
    return ccall(
        (:BIYOS_copymdl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_env}, Ptr{Ptr{BIYOS_model}}),
        mdl,
        env,
        copy,
    )
end

function BIYOS_cmpmdl(a, b, same)
    return ccall(
        (:BIYOS_cmpmdl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_model}, Ptr{BIYOS_int}),
        a,
        b,
        same,
    )
end

function BIYOS_freemdl(mdl)
    return ccall(
        (:BIYOS_freemdl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model},),
        mdl,
    )
end

function BIYOS_readmdl(env, path, fmt, mdl)
    return ccall(
        (:BIYOS_readmdl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Cstring, BIYOS_int, Ptr{Ptr{BIYOS_model}}),
        env,
        path,
        fmt,
        mdl,
    )
end

function BIYOS_writemdl(mdl, path, fmt)
    return ccall(
        (:BIYOS_writemdl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Cstring, BIYOS_int),
        mdl,
        path,
        fmt,
    )
end

function BIYOS_readrepro(env, path, mdl)
    return ccall(
        (:BIYOS_readrepro, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Cstring, Ptr{Ptr{BIYOS_model}}),
        env,
        path,
        mdl,
    )
end

function BIYOS_writerepro(mdl, path)
    return ccall(
        (:BIYOS_writerepro, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Cstring),
        mdl,
        path,
    )
end

function BIYOS_setmdlname(mdl, name)
    return ccall(
        (:BIYOS_setmdlname, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Cstring),
        mdl,
        name,
    )
end

function BIYOS_getmdlname(mdl, name)
    return ccall(
        (:BIYOS_getmdlname, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{Cstring}),
        mdl,
        name,
    )
end

function BIYOS_delmdlname(mdl)
    return ccall(
        (:BIYOS_delmdlname, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model},),
        mdl,
    )
end

function BIYOS_addvar(mdl, n, knd, lb, ub, pos)
    return ccall(
        (:BIYOS_addvar, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_int}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_index}),
        mdl,
        n,
        knd,
        lb,
        ub,
        pos,
    )
end

function BIYOS_setvarbndsp(mdl, n, var, lb, ub)
    return ccall(
        (:BIYOS_setvarbndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        lb,
        ub,
    )
end

function BIYOS_setvarbndrg(mdl, beg, var"end", lb, ub)
    return ccall(
        (:BIYOS_setvarbndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        lb,
        ub,
    )
end

function BIYOS_getvarbndsp(mdl, n, var, lb, ub)
    return ccall(
        (:BIYOS_getvarbndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        lb,
        ub,
    )
end

function BIYOS_getvarbndrg(mdl, beg, var"end", lb, ub)
    return ccall(
        (:BIYOS_getvarbndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        lb,
        ub,
    )
end

function BIYOS_setvarkndsp(mdl, n, var, knd)
    return ccall(
        (:BIYOS_setvarkndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        n,
        var,
        knd,
    )
end

function BIYOS_setvarkndrg(mdl, beg, var"end", knd)
    return ccall(
        (:BIYOS_setvarkndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_int}),
        mdl,
        beg,
        var"end",
        knd,
    )
end

function BIYOS_getvarkndsp(mdl, n, var, knd)
    return ccall(
        (:BIYOS_getvarkndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        n,
        var,
        knd,
    )
end

function BIYOS_getvarkndrg(mdl, beg, var"end", knd)
    return ccall(
        (:BIYOS_getvarkndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_int}),
        mdl,
        beg,
        var"end",
        knd,
    )
end

function BIYOS_setvartolsp(mdl, n, var, atol, rtol)
    return ccall(
        (:BIYOS_setvartolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        atol,
        rtol,
    )
end

function BIYOS_setvartolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_setvartolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_getvartolsp(mdl, n, var, atol, rtol)
    return ccall(
        (:BIYOS_getvartolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        atol,
        rtol,
    )
end

function BIYOS_getvartolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_getvartolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_delvartolsp(mdl, n, var)
    return ccall(
        (:BIYOS_delvartolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        var,
    )
end

function BIYOS_delvartolrg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delvartolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_setvarstartsp(mdl, n, var, start)
    return ccall(
        (:BIYOS_setvarstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        start,
    )
end

function BIYOS_setvarstartrg(mdl, beg, var"end", start)
    return ccall(
        (:BIYOS_setvarstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        start,
    )
end

function BIYOS_getvarstartsp(mdl, n, var, start)
    return ccall(
        (:BIYOS_getvarstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        start,
    )
end

function BIYOS_getvarstartrg(mdl, beg, var"end", start)
    return ccall(
        (:BIYOS_getvarstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        start,
    )
end

function BIYOS_delvarstartsp(mdl, n, var)
    return ccall(
        (:BIYOS_delvarstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        var,
    )
end

function BIYOS_delvarstartrg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delvarstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_setvarmulstartsp(mdl, n, var, mulstart)
    return ccall(
        (:BIYOS_setvarmulstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        mulstart,
    )
end

function BIYOS_setvarmulstartrg(mdl, beg, var"end", mulstart)
    return ccall(
        (:BIYOS_setvarmulstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        mulstart,
    )
end

function BIYOS_getvarmulstartsp(mdl, n, var, mulstart)
    return ccall(
        (:BIYOS_getvarmulstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        mulstart,
    )
end

function BIYOS_getvarmulstartrg(mdl, beg, var"end", mulstart)
    return ccall(
        (:BIYOS_getvarmulstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        mulstart,
    )
end

function BIYOS_delvarmulstartsp(mdl, n, var)
    return ccall(
        (:BIYOS_delvarmulstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        var,
    )
end

function BIYOS_delvarmulstartrg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delvarmulstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_getnvar(mdl, n)
    return ccall(
        (:BIYOS_getnvar, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_getvarsp(mdl, n, var, knd, lb, ub)
    return ccall(
        (:BIYOS_getvarsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        knd,
        lb,
        ub,
    )
end

function BIYOS_getvarrg(mdl, beg, var"end", knd, lb, ub)
    return ccall(
        (:BIYOS_getvarrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_int}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        knd,
        lb,
        ub,
    )
end

function BIYOS_setvarnamesp(mdl, n, var, name)
    return ccall(
        (:BIYOS_setvarnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        var,
        name,
    )
end

function BIYOS_setvarnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_setvarnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_getvarnamesp(mdl, n, var, name)
    return ccall(
        (:BIYOS_getvarnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        var,
        name,
    )
end

function BIYOS_getvarnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getvarnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_findvar(mdl, n, name, var)
    return ccall(
        (:BIYOS_findvar, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cstring}, Ptr{BIYOS_index}),
        mdl,
        n,
        name,
        var,
    )
end

function BIYOS_delvarnamesp(mdl, n, var)
    return ccall(
        (:BIYOS_delvarnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        var,
    )
end

function BIYOS_delvarnamerg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delvarnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_delvarsp(mdl, n, var, map)
    return ccall(
        (:BIYOS_delvarsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        var,
        map,
    )
end

function BIYOS_delvarrg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delvarrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_addfun(mdl, n, pos)
    return ccall(
        (:BIYOS_addfun, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        pos,
    )
end

function BIYOS_getnfun(mdl, n)
    return ccall(
        (:BIYOS_getnfun, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_addcstsp(mdl, n, fun, cst)
    return ccall(
        (:BIYOS_addcstsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        fun,
        cst,
    )
end

function BIYOS_addcstrg(mdl, beg, var"end", cst)
    return ccall(
        (:BIYOS_addcstrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cst,
    )
end

function BIYOS_setcstsp(mdl, n, fun, cst)
    return ccall(
        (:BIYOS_setcstsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        fun,
        cst,
    )
end

function BIYOS_setcstrg(mdl, beg, var"end", cst)
    return ccall(
        (:BIYOS_setcstrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cst,
    )
end

function BIYOS_getcstsp(mdl, n, fun, cst)
    return ccall(
        (:BIYOS_getcstsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        fun,
        cst,
    )
end

function BIYOS_getcstrg(mdl, beg, var"end", cst)
    return ccall(
        (:BIYOS_getcstrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cst,
    )
end

function BIYOS_setfunnamesp(mdl, n, fun, name)
    return ccall(
        (:BIYOS_setfunnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        fun,
        name,
    )
end

function BIYOS_setfunnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_setfunnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_getfunnamesp(mdl, n, fun, name)
    return ccall(
        (:BIYOS_getfunnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        fun,
        name,
    )
end

function BIYOS_getfunnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getfunnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_findfun(mdl, n, name, fun)
    return ccall(
        (:BIYOS_findfun, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cstring}, Ptr{BIYOS_index}),
        mdl,
        n,
        name,
        fun,
    )
end

function BIYOS_delfunnamesp(mdl, n, fun)
    return ccall(
        (:BIYOS_delfunnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        fun,
    )
end

function BIYOS_delfunnamerg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delfunnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_delfunsp(mdl, n, fun, map)
    return ccall(
        (:BIYOS_delfunsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        fun,
        map,
    )
end

function BIYOS_delfunrg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delfunrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_clrfunsp(mdl, n, fun)
    return ccall(
        (:BIYOS_clrfunsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        fun,
    )
end

function BIYOS_clrfunrg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_clrfunrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_addlinterm(mdl, nnz, fun, var, coef)
    return ccall(
        (:BIYOS_addlinterm, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_offset, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        nnz,
        fun,
        var,
        coef,
    )
end

function BIYOS_addrlintermsp(mdl, n, fun, cnt, var, coef)
    return ccall(
        (:BIYOS_addrlintermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        fun,
        cnt,
        var,
        coef,
    )
end

function BIYOS_addrlintermrg(mdl, beg, var"end", cnt, var, coef)
    return ccall(
        (:BIYOS_addrlintermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cnt,
        var,
        coef,
    )
end

function BIYOS_addclintermsp(mdl, n, var, cnt, fun, coef)
    return ccall(
        (:BIYOS_addclintermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        cnt,
        fun,
        coef,
    )
end

function BIYOS_addclintermrg(mdl, beg, var"end", cnt, fun, coef)
    return ccall(
        (:BIYOS_addclintermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cnt,
        fun,
        coef,
    )
end

function BIYOS_getnrlintermsp(mdl, n, fun, nnz)
    return ccall(
        (:BIYOS_getnrlintermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        fun,
        nnz,
    )
end

function BIYOS_getnrlintermrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getnrlintermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_getrlintermsp(mdl, n, fun, cap, cnt, var, coef)
    return ccall(
        (:BIYOS_getrlintermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        fun,
        cap,
        cnt,
        var,
        coef,
    )
end

function BIYOS_getrlintermrg(mdl, beg, var"end", cap, cnt, var, coef)
    return ccall(
        (:BIYOS_getrlintermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cap,
        cnt,
        var,
        coef,
    )
end

function BIYOS_getnclintermsp(mdl, n, var, nnz)
    return ccall(
        (:BIYOS_getnclintermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        var,
        nnz,
    )
end

function BIYOS_getnclintermrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getnclintermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_getclintermsp(mdl, n, var, cap, cnt, fun, coef)
    return ccall(
        (:BIYOS_getclintermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        var,
        cap,
        cnt,
        fun,
        coef,
    )
end

function BIYOS_getclintermrg(mdl, beg, var"end", cap, cnt, fun, coef)
    return ccall(
        (:BIYOS_getclintermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cap,
        cnt,
        fun,
        coef,
    )
end

function BIYOS_addquadterm(mdl, nnz, fun, var1, var2, coef)
    return ccall(
        (:BIYOS_addquadterm, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_offset, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        nnz,
        fun,
        var1,
        var2,
        coef,
    )
end

function BIYOS_addquadtermsp(mdl, n, fun, cnt, var1, var2, coef)
    return ccall(
        (:BIYOS_addquadtermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        fun,
        cnt,
        var1,
        var2,
        coef,
    )
end

function BIYOS_addquadtermrg(mdl, beg, var"end", cnt, var1, var2, coef)
    return ccall(
        (:BIYOS_addquadtermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cnt,
        var1,
        var2,
        coef,
    )
end

function BIYOS_getnquadtermsp(mdl, n, fun, nnz)
    return ccall(
        (:BIYOS_getnquadtermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        fun,
        nnz,
    )
end

function BIYOS_getnquadtermrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getnquadtermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_getquadtermsp(mdl, n, fun, cap, cnt, var1, var2, coef)
    return ccall(
        (:BIYOS_getquadtermsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        fun,
        cap,
        cnt,
        var1,
        var2,
        coef,
    )
end

function BIYOS_getquadtermrg(mdl, beg, var"end", cap, cnt, var1, var2, coef)
    return ccall(
        (:BIYOS_getquadtermrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cap,
        cnt,
        var1,
        var2,
        coef,
    )
end

function BIYOS_addcon(mdl, n, fun, lb, ub, pos)
    return ccall(
        (:BIYOS_addcon, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_index}),
        mdl,
        n,
        fun,
        lb,
        ub,
        pos,
    )
end

function BIYOS_setconbndsp(mdl, n, con, lb, ub)
    return ccall(
        (:BIYOS_setconbndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        con,
        lb,
        ub,
    )
end

function BIYOS_setconbndrg(mdl, beg, var"end", lb, ub)
    return ccall(
        (:BIYOS_setconbndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        lb,
        ub,
    )
end

function BIYOS_getconbndsp(mdl, n, con, lb, ub)
    return ccall(
        (:BIYOS_getconbndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        con,
        lb,
        ub,
    )
end

function BIYOS_getconbndrg(mdl, beg, var"end", lb, ub)
    return ccall(
        (:BIYOS_getconbndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        lb,
        ub,
    )
end

function BIYOS_setcontolsp(mdl, n, con, atol, rtol)
    return ccall(
        (:BIYOS_setcontolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        con,
        atol,
        rtol,
    )
end

function BIYOS_setcontolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_setcontolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_getcontolsp(mdl, n, con, atol, rtol)
    return ccall(
        (:BIYOS_getcontolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        con,
        atol,
        rtol,
    )
end

function BIYOS_getcontolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_getcontolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_delcontolsp(mdl, n, con)
    return ccall(
        (:BIYOS_delcontolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        con,
    )
end

function BIYOS_delcontolrg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delcontolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_setconmulstartsp(mdl, n, con, mulstart)
    return ccall(
        (:BIYOS_setconmulstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        con,
        mulstart,
    )
end

function BIYOS_setconmulstartrg(mdl, beg, var"end", mulstart)
    return ccall(
        (:BIYOS_setconmulstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        mulstart,
    )
end

function BIYOS_getconmulstartsp(mdl, n, con, mulstart)
    return ccall(
        (:BIYOS_getconmulstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        con,
        mulstart,
    )
end

function BIYOS_getconmulstartrg(mdl, beg, var"end", mulstart)
    return ccall(
        (:BIYOS_getconmulstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        mulstart,
    )
end

function BIYOS_delconmulstartsp(mdl, n, con)
    return ccall(
        (:BIYOS_delconmulstartsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        con,
    )
end

function BIYOS_delconmulstartrg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delconmulstartrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_getncon(mdl, n)
    return ccall(
        (:BIYOS_getncon, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_getconsp(mdl, n, con, fun, lb, ub)
    return ccall(
        (:BIYOS_getconsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        con,
        fun,
        lb,
        ub,
    )
end

function BIYOS_getconrg(mdl, beg, var"end", fun, lb, ub)
    return ccall(
        (:BIYOS_getconrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        fun,
        lb,
        ub,
    )
end

function BIYOS_setconnamesp(mdl, n, con, name)
    return ccall(
        (:BIYOS_setconnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        con,
        name,
    )
end

function BIYOS_setconnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_setconnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_getconnamesp(mdl, n, con, name)
    return ccall(
        (:BIYOS_getconnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        con,
        name,
    )
end

function BIYOS_getconnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getconnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_findcon(mdl, n, name, con)
    return ccall(
        (:BIYOS_findcon, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cstring}, Ptr{BIYOS_index}),
        mdl,
        n,
        name,
        con,
    )
end

function BIYOS_delconnamesp(mdl, n, con)
    return ccall(
        (:BIYOS_delconnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        con,
    )
end

function BIYOS_delconnamerg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delconnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_delconsp(mdl, n, con, map)
    return ccall(
        (:BIYOS_delconsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        con,
        map,
    )
end

function BIYOS_delconrg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delconrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_addobj(mdl, n, fun, sense, prio, coef, pos)
    return ccall(
        (:BIYOS_addobj, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}, Ptr{BIYOS_int}, Ptr{BIYOS_real}, Ptr{BIYOS_index}),
        mdl,
        n,
        fun,
        sense,
        prio,
        coef,
        pos,
    )
end

function BIYOS_setobjsensesp(mdl, n, obj, sense)
    return ccall(
        (:BIYOS_setobjsensesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        n,
        obj,
        sense,
    )
end

function BIYOS_setobjsenserg(mdl, beg, var"end", sense)
    return ccall(
        (:BIYOS_setobjsenserg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_int}),
        mdl,
        beg,
        var"end",
        sense,
    )
end

function BIYOS_getobjsensesp(mdl, n, obj, sense)
    return ccall(
        (:BIYOS_getobjsensesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        n,
        obj,
        sense,
    )
end

function BIYOS_getobjsenserg(mdl, beg, var"end", sense)
    return ccall(
        (:BIYOS_getobjsenserg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_int}),
        mdl,
        beg,
        var"end",
        sense,
    )
end

function BIYOS_setobjpriosp(mdl, n, obj, prio)
    return ccall(
        (:BIYOS_setobjpriosp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        n,
        obj,
        prio,
    )
end

function BIYOS_setobjpriorg(mdl, beg, var"end", prio)
    return ccall(
        (:BIYOS_setobjpriorg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_int}),
        mdl,
        beg,
        var"end",
        prio,
    )
end

function BIYOS_getobjpriosp(mdl, n, obj, prio)
    return ccall(
        (:BIYOS_getobjpriosp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        n,
        obj,
        prio,
    )
end

function BIYOS_getobjpriorg(mdl, beg, var"end", prio)
    return ccall(
        (:BIYOS_getobjpriorg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_int}),
        mdl,
        beg,
        var"end",
        prio,
    )
end

function BIYOS_setobjcoefsp(mdl, n, obj, coef)
    return ccall(
        (:BIYOS_setobjcoefsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        obj,
        coef,
    )
end

function BIYOS_setobjcoefrg(mdl, beg, var"end", coef)
    return ccall(
        (:BIYOS_setobjcoefrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        coef,
    )
end

function BIYOS_getobjcoefsp(mdl, n, obj, coef)
    return ccall(
        (:BIYOS_getobjcoefsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        obj,
        coef,
    )
end

function BIYOS_getobjcoefrg(mdl, beg, var"end", coef)
    return ccall(
        (:BIYOS_getobjcoefrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        coef,
    )
end

function BIYOS_setobjtolsp(mdl, n, obj, atol, rtol)
    return ccall(
        (:BIYOS_setobjtolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        obj,
        atol,
        rtol,
    )
end

function BIYOS_setobjtolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_setobjtolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_getobjtolsp(mdl, n, obj, atol, rtol)
    return ccall(
        (:BIYOS_getobjtolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        obj,
        atol,
        rtol,
    )
end

function BIYOS_getobjtolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_getobjtolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_getnobj(mdl, n)
    return ccall(
        (:BIYOS_getnobj, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_getobjsp(mdl, n, obj, fun, sense, prio, coef)
    return ccall(
        (:BIYOS_getobjsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_int}, Ptr{BIYOS_int}, Ptr{BIYOS_real}),
        mdl,
        n,
        obj,
        fun,
        sense,
        prio,
        coef,
    )
end

function BIYOS_getobjrg(mdl, beg, var"end", fun, sense, prio, coef)
    return ccall(
        (:BIYOS_getobjrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}, Ptr{BIYOS_int}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        fun,
        sense,
        prio,
        coef,
    )
end

function BIYOS_setobjnamesp(mdl, n, obj, name)
    return ccall(
        (:BIYOS_setobjnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        obj,
        name,
    )
end

function BIYOS_setobjnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_setobjnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_getobjnamesp(mdl, n, obj, name)
    return ccall(
        (:BIYOS_getobjnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        obj,
        name,
    )
end

function BIYOS_getobjnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getobjnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_findobj(mdl, n, name, obj)
    return ccall(
        (:BIYOS_findobj, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cstring}, Ptr{BIYOS_index}),
        mdl,
        n,
        name,
        obj,
    )
end

function BIYOS_delobjnamesp(mdl, n, obj)
    return ccall(
        (:BIYOS_delobjnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        obj,
    )
end

function BIYOS_delobjnamerg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delobjnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_delobjsp(mdl, n, obj, map)
    return ccall(
        (:BIYOS_delobjsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        obj,
        map,
    )
end

function BIYOS_delobjrg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delobjrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_addind(mdl, n, var, val, fun, lb, ub, pos)
    return ccall(
        (:BIYOS_addind, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_index}),
        mdl,
        n,
        var,
        val,
        fun,
        lb,
        ub,
        pos,
    )
end

function BIYOS_setindbndsp(mdl, n, ind, lb, ub)
    return ccall(
        (:BIYOS_setindbndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        ind,
        lb,
        ub,
    )
end

function BIYOS_setindbndrg(mdl, beg, var"end", lb, ub)
    return ccall(
        (:BIYOS_setindbndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        lb,
        ub,
    )
end

function BIYOS_getindbndsp(mdl, n, ind, lb, ub)
    return ccall(
        (:BIYOS_getindbndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        ind,
        lb,
        ub,
    )
end

function BIYOS_getindbndrg(mdl, beg, var"end", lb, ub)
    return ccall(
        (:BIYOS_getindbndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        lb,
        ub,
    )
end

function BIYOS_setindvarsp(mdl, n, ind, var, val)
    return ccall(
        (:BIYOS_setindvarsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        n,
        ind,
        var,
        val,
    )
end

function BIYOS_setindvarrg(mdl, beg, var"end", var, val)
    return ccall(
        (:BIYOS_setindvarrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        beg,
        var"end",
        var,
        val,
    )
end

function BIYOS_getindvarsp(mdl, n, ind, var, val)
    return ccall(
        (:BIYOS_getindvarsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        n,
        ind,
        var,
        val,
    )
end

function BIYOS_getindvarrg(mdl, beg, var"end", var, val)
    return ccall(
        (:BIYOS_getindvarrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}),
        mdl,
        beg,
        var"end",
        var,
        val,
    )
end

function BIYOS_getnind(mdl, n)
    return ccall(
        (:BIYOS_getnind, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_getindsp(mdl, n, ind, var, val, fun, lb, ub)
    return ccall(
        (:BIYOS_getindsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_int}, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        ind,
        var,
        val,
        fun,
        lb,
        ub,
    )
end

function BIYOS_getindrg(mdl, beg, var"end", var, val, fun, lb, ub)
    return ccall(
        (:BIYOS_getindrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_int}, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        var,
        val,
        fun,
        lb,
        ub,
    )
end

function BIYOS_setindnamesp(mdl, n, ind, name)
    return ccall(
        (:BIYOS_setindnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        ind,
        name,
    )
end

function BIYOS_setindnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_setindnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_getindnamesp(mdl, n, ind, name)
    return ccall(
        (:BIYOS_getindnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        ind,
        name,
    )
end

function BIYOS_getindnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getindnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_findind(mdl, n, name, ind)
    return ccall(
        (:BIYOS_findind, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cstring}, Ptr{BIYOS_index}),
        mdl,
        n,
        name,
        ind,
    )
end

function BIYOS_delindnamesp(mdl, n, ind)
    return ccall(
        (:BIYOS_delindnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        ind,
    )
end

function BIYOS_delindnamerg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delindnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_delindsp(mdl, n, ind, map)
    return ccall(
        (:BIYOS_delindsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        ind,
        map,
    )
end

function BIYOS_delindrg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delindrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_addsos(mdl, n, knd, cnt, var, coef, pos)
    return ccall(
        (:BIYOS_addsos, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_index}),
        mdl,
        n,
        knd,
        cnt,
        var,
        coef,
        pos,
    )
end

function BIYOS_getnsos(mdl, n)
    return ccall(
        (:BIYOS_getnsos, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_getnsosvarsp(mdl, n, sos, nnz)
    return ccall(
        (:BIYOS_getnsosvarsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        sos,
        nnz,
    )
end

function BIYOS_getnsosvarrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getnsosvarrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_getsossp(mdl, n, sos, cap, knd, cnt, var, coef)
    return ccall(
        (:BIYOS_getsossp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        n,
        sos,
        cap,
        knd,
        cnt,
        var,
        coef,
    )
end

function BIYOS_getsosrg(mdl, beg, var"end", cap, knd, cnt, var, coef)
    return ccall(
        (:BIYOS_getsosrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cap,
        knd,
        cnt,
        var,
        coef,
    )
end

function BIYOS_setsosnamesp(mdl, n, sos, name)
    return ccall(
        (:BIYOS_setsosnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        sos,
        name,
    )
end

function BIYOS_setsosnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_setsosnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_getsosnamesp(mdl, n, sos, name)
    return ccall(
        (:BIYOS_getsosnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        sos,
        name,
    )
end

function BIYOS_getsosnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getsosnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_findsos(mdl, n, name, sos)
    return ccall(
        (:BIYOS_findsos, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cstring}, Ptr{BIYOS_index}),
        mdl,
        n,
        name,
        sos,
    )
end

function BIYOS_delsosnamesp(mdl, n, sos)
    return ccall(
        (:BIYOS_delsosnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        sos,
    )
end

function BIYOS_delsosnamerg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delsosnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_delsossp(mdl, n, sos, map)
    return ccall(
        (:BIYOS_delsossp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        sos,
        map,
    )
end

function BIYOS_delsosrg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delsosrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_addpwl(mdl, n, cnt, x, y, pos)
    return ccall(
        (:BIYOS_addpwl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_offset}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_index}),
        mdl,
        n,
        cnt,
        x,
        y,
        pos,
    )
end

function BIYOS_getnpwl(mdl, n)
    return ccall(
        (:BIYOS_getnpwl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_getnpwlptsp(mdl, n, pwl, nnz)
    return ccall(
        (:BIYOS_getnpwlptsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        pwl,
        nnz,
    )
end

function BIYOS_getnpwlptrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getnpwlptrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_getpwlsp(mdl, n, pwl, cap, cnt, x, y)
    return ccall(
        (:BIYOS_getpwlsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        pwl,
        cap,
        cnt,
        x,
        y,
    )
end

function BIYOS_getpwlrg(mdl, beg, var"end", cap, cnt, x, y)
    return ccall(
        (:BIYOS_getpwlrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cap,
        cnt,
        x,
        y,
    )
end

function BIYOS_addpwlnode(mdl, pwl, arg, node)
    return ccall(
        (:BIYOS_addpwlnode, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_offset, Ptr{BIYOS_offset}),
        mdl,
        pwl,
        arg,
        node,
    )
end

function BIYOS_addcone(mdl, n, knd, cnt, fun, prmcnt, prm, pos)
    return ccall(
        (:BIYOS_addcone, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}, Ptr{BIYOS_offset}, Ptr{BIYOS_real}, Ptr{BIYOS_index}),
        mdl,
        n,
        knd,
        cnt,
        fun,
        prmcnt,
        prm,
        pos,
    )
end

function BIYOS_setconetolsp(mdl, n, cone, atol, rtol)
    return ccall(
        (:BIYOS_setconetolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        cone,
        atol,
        rtol,
    )
end

function BIYOS_setconetolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_setconetolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_getconetolsp(mdl, n, cone, atol, rtol)
    return ccall(
        (:BIYOS_getconetolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        cone,
        atol,
        rtol,
    )
end

function BIYOS_getconetolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_getconetolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_delconetolsp(mdl, n, cone)
    return ccall(
        (:BIYOS_delconetolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        cone,
    )
end

function BIYOS_delconetolrg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delconetolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_getncone(mdl, n)
    return ccall(
        (:BIYOS_getncone, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_getnconefunsp(mdl, n, cone, nnz)
    return ccall(
        (:BIYOS_getnconefunsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        cone,
        nnz,
    )
end

function BIYOS_getnconefunrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getnconefunrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_getconesp(mdl, n, cone, cap, knd, cnt, fun)
    return ccall(
        (:BIYOS_getconesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}),
        mdl,
        n,
        cone,
        cap,
        knd,
        cnt,
        fun,
    )
end

function BIYOS_getconerg(mdl, beg, var"end", cap, knd, cnt, fun)
    return ccall(
        (:BIYOS_getconerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        cap,
        knd,
        cnt,
        fun,
    )
end

function BIYOS_getnconeprmsp(mdl, n, cone, nnz)
    return ccall(
        (:BIYOS_getnconeprmsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        cone,
        nnz,
    )
end

function BIYOS_getnconeprmrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getnconeprmrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_getconeprmsp(mdl, n, cone, cap, prmcnt, prm)
    return ccall(
        (:BIYOS_getconeprmsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_real}),
        mdl,
        n,
        cone,
        cap,
        prmcnt,
        prm,
    )
end

function BIYOS_getconeprmrg(mdl, beg, var"end", cap, prmcnt, prm)
    return ccall(
        (:BIYOS_getconeprmrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cap,
        prmcnt,
        prm,
    )
end

function BIYOS_setconenamesp(mdl, n, cone, name)
    return ccall(
        (:BIYOS_setconenamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        cone,
        name,
    )
end

function BIYOS_setconenamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_setconenamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_getconenamesp(mdl, n, cone, name)
    return ccall(
        (:BIYOS_getconenamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        cone,
        name,
    )
end

function BIYOS_getconenamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getconenamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_findcone(mdl, n, name, cone)
    return ccall(
        (:BIYOS_findcone, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cstring}, Ptr{BIYOS_index}),
        mdl,
        n,
        name,
        cone,
    )
end

function BIYOS_delconenamesp(mdl, n, cone)
    return ccall(
        (:BIYOS_delconenamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        cone,
    )
end

function BIYOS_delconenamerg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delconenamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_delconesp(mdl, n, cone, map)
    return ccall(
        (:BIYOS_delconesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        cone,
        map,
    )
end

function BIYOS_delconerg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delconerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_addccon(mdl, n, fun1, fun2, lb, ub, pos)
    return ccall(
        (:BIYOS_addccon, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_index}),
        mdl,
        n,
        fun1,
        fun2,
        lb,
        ub,
        pos,
    )
end

function BIYOS_setcconbndsp(mdl, n, ccon, lb, ub)
    return ccall(
        (:BIYOS_setcconbndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        ccon,
        lb,
        ub,
    )
end

function BIYOS_setcconbndrg(mdl, beg, var"end", lb, ub)
    return ccall(
        (:BIYOS_setcconbndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        lb,
        ub,
    )
end

function BIYOS_getcconbndsp(mdl, n, ccon, lb, ub)
    return ccall(
        (:BIYOS_getcconbndsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        ccon,
        lb,
        ub,
    )
end

function BIYOS_getcconbndrg(mdl, beg, var"end", lb, ub)
    return ccall(
        (:BIYOS_getcconbndrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        lb,
        ub,
    )
end

function BIYOS_setccontolsp(mdl, n, ccon, atol, rtol)
    return ccall(
        (:BIYOS_setccontolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        ccon,
        atol,
        rtol,
    )
end

function BIYOS_setccontolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_setccontolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_getccontolsp(mdl, n, ccon, atol, rtol)
    return ccall(
        (:BIYOS_getccontolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        ccon,
        atol,
        rtol,
    )
end

function BIYOS_getccontolrg(mdl, beg, var"end", atol, rtol)
    return ccall(
        (:BIYOS_getccontolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        atol,
        rtol,
    )
end

function BIYOS_delccontolsp(mdl, n, ccon)
    return ccall(
        (:BIYOS_delccontolsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        ccon,
    )
end

function BIYOS_delccontolrg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delccontolrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_getnccon(mdl, n)
    return ccall(
        (:BIYOS_getnccon, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_index}),
        mdl,
        n,
    )
end

function BIYOS_getcconsp(mdl, n, ccon, fun1, fun2, lb, ub)
    return ccall(
        (:BIYOS_getcconsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        n,
        ccon,
        fun1,
        fun2,
        lb,
        ub,
    )
end

function BIYOS_getcconrg(mdl, beg, var"end", fun1, fun2, lb, ub)
    return ccall(
        (:BIYOS_getcconrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        fun1,
        fun2,
        lb,
        ub,
    )
end

function BIYOS_setcconnamesp(mdl, n, ccon, name)
    return ccall(
        (:BIYOS_setcconnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        ccon,
        name,
    )
end

function BIYOS_setcconnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_setcconnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_getcconnamesp(mdl, n, ccon, name)
    return ccall(
        (:BIYOS_getcconnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cstring}),
        mdl,
        n,
        ccon,
        name,
    )
end

function BIYOS_getcconnamerg(mdl, beg, var"end", name)
    return ccall(
        (:BIYOS_getcconnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{Cstring}),
        mdl,
        beg,
        var"end",
        name,
    )
end

function BIYOS_findccon(mdl, n, name, ccon)
    return ccall(
        (:BIYOS_findccon, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cstring}, Ptr{BIYOS_index}),
        mdl,
        n,
        name,
        ccon,
    )
end

function BIYOS_delcconnamesp(mdl, n, ccon)
    return ccall(
        (:BIYOS_delcconnamesp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        n,
        ccon,
    )
end

function BIYOS_delcconnamerg(mdl, beg, var"end")
    return ccall(
        (:BIYOS_delcconnamerg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index),
        mdl,
        beg,
        var"end",
    )
end

function BIYOS_delcconsp(mdl, n, ccon, map)
    return ccall(
        (:BIYOS_delcconsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        ccon,
        map,
    )
end

function BIYOS_delcconrg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delcconrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_addvarnode(mdl, var, node)
    return ccall(
        (:BIYOS_addvarnode, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        var,
        node,
    )
end

function BIYOS_addnode(mdl, op, n, arg, val, node)
    return ccall(
        (:BIYOS_addnode, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_int, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_real}, Ptr{BIYOS_offset}),
        mdl,
        op,
        n,
        arg,
        val,
        node,
    )
end

function BIYOS_addexpr(mdl, n, cnt, code, arg, val, node)
    return ccall(
        (:BIYOS_addexpr, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_offset}, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_real}, Ptr{BIYOS_offset}),
        mdl,
        n,
        cnt,
        code,
        arg,
        val,
        node,
    )
end

function BIYOS_attachexprsp(mdl, n, fun, node)
    return ccall(
        (:BIYOS_attachexprsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        fun,
        node,
    )
end

function BIYOS_attachexprrg(mdl, beg, var"end", node)
    return ccall(
        (:BIYOS_attachexprrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        node,
    )
end

function BIYOS_getnexprsp(mdl, n, fun, nnz, nval)
    return ccall(
        (:BIYOS_getnexprsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}, Ptr{BIYOS_offset}),
        mdl,
        n,
        fun,
        nnz,
        nval,
    )
end

function BIYOS_getnexprrg(mdl, beg, var"end", nnz, nval)
    return ccall(
        (:BIYOS_getnexprrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
        nval,
    )
end

function BIYOS_getexprsp(mdl, n, fun, cap, valcap, cnt, code, arg, val)
    return ccall(
        (:BIYOS_getexprsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_real}),
        mdl,
        n,
        fun,
        cap,
        valcap,
        cnt,
        code,
        arg,
        val,
    )
end

function BIYOS_getexprrg(mdl, beg, var"end", cap, valcap, cnt, code, arg, val)
    return ccall(
        (:BIYOS_getexprrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_int}, Ptr{BIYOS_offset}, Ptr{BIYOS_real}),
        mdl,
        beg,
        var"end",
        cap,
        valcap,
        cnt,
        code,
        arg,
        val,
    )
end

function BIYOS_addcb(mdl, m, fun, n, var, data, cb)
    return ccall(
        (:BIYOS_addcb, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_index, Ptr{BIYOS_index}, Ptr{Cvoid}, Ptr{BIYOS_index}),
        mdl,
        m,
        fun,
        n,
        var,
        data,
        cb,
    )
end

function BIYOS_setcbf(mdl, cb, f)
    return ccall(
        (:BIYOS_setcbf, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_cbf),
        mdl,
        cb,
        f,
    )
end

function BIYOS_setcbg(mdl, cb, nnz, fun, var, g)
    return ccall(
        (:BIYOS_setcbg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_offset, Ptr{BIYOS_index}, Ptr{BIYOS_index}, BIYOS_cbg),
        mdl,
        cb,
        nnz,
        fun,
        var,
        g,
    )
end

function BIYOS_setcbh(mdl, cb, nnz, var1, var2, h)
    return ccall(
        (:BIYOS_setcbh, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_offset, Ptr{BIYOS_index}, Ptr{BIYOS_index}, BIYOS_cbh),
        mdl,
        cb,
        nnz,
        var1,
        var2,
        h,
    )
end

function BIYOS_setcbhv(mdl, cb, hv)
    return ccall(
        (:BIYOS_setcbhv, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_cbhv),
        mdl,
        cb,
        hv,
    )
end

function BIYOS_setcbdata(mdl, cb, data)
    return ccall(
        (:BIYOS_setcbdata, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Cvoid}),
        mdl,
        cb,
        data,
    )
end

function BIYOS_getcbdata(mdl, cb, data)
    return ccall(
        (:BIYOS_getcbdata, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{Ptr{Cvoid}}),
        mdl,
        cb,
        data,
    )
end

function BIYOS_getncbfun(mdl, cb, n)
    return ccall(
        (:BIYOS_getncbfun, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        cb,
        n,
    )
end

function BIYOS_getcbfun(mdl, cb, cap, fun)
    return ccall(
        (:BIYOS_getcbfun, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        cb,
        cap,
        fun,
    )
end

function BIYOS_getncbvar(mdl, cb, n)
    return ccall(
        (:BIYOS_getncbvar, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        cb,
        n,
    )
end

function BIYOS_getcbvar(mdl, cb, cap, var)
    return ccall(
        (:BIYOS_getcbvar, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        cb,
        cap,
        var,
    )
end

function BIYOS_delcbsp(mdl, n, cb, map)
    return ccall(
        (:BIYOS_delcbsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_index}),
        mdl,
        n,
        cb,
        map,
    )
end

function BIYOS_delcbrg(mdl, beg, var"end", map)
    return ccall(
        (:BIYOS_delcbrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        map,
    )
end

function BIYOS_evalf(mdl, x, f)
    return ccall(
        (:BIYOS_evalf, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        x,
        f,
    )
end

function BIYOS_evalg(mdl, x, g)
    return ccall(
        (:BIYOS_evalg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        x,
        g,
    )
end

function BIYOS_evalh(mdl, x, w, h)
    return ccall(
        (:BIYOS_evalh, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        x,
        w,
        h,
    )
end

function BIYOS_evalhv(mdl, x, w, v, hv)
    return ccall(
        (:BIYOS_evalhv, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        mdl,
        x,
        w,
        v,
        hv,
    )
end

function BIYOS_getngpatsp(mdl, n, fun, nnz)
    return ccall(
        (:BIYOS_getngpatsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        fun,
        nnz,
    )
end

function BIYOS_getngpatrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getngpatrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_getgpatsp(mdl, n, fun, cap, cnt, var)
    return ccall(
        (:BIYOS_getgpatsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}),
        mdl,
        n,
        fun,
        cap,
        cnt,
        var,
    )
end

function BIYOS_getgpatrg(mdl, beg, var"end", cap, cnt, var)
    return ccall(
        (:BIYOS_getgpatrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        cap,
        cnt,
        var,
    )
end

function BIYOS_getnhpatsp(mdl, n, col, nnz)
    return ccall(
        (:BIYOS_getnhpatsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_offset}),
        mdl,
        n,
        col,
        nnz,
    )
end

function BIYOS_getnhpatrg(mdl, beg, var"end", nnz)
    return ccall(
        (:BIYOS_getnhpatrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, Ptr{BIYOS_offset}),
        mdl,
        beg,
        var"end",
        nnz,
    )
end

function BIYOS_gethpatsp(mdl, n, col, cap, cnt, row)
    return ccall(
        (:BIYOS_gethpatsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, Ptr{BIYOS_index}, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}),
        mdl,
        n,
        col,
        cap,
        cnt,
        row,
    )
end

function BIYOS_gethpatrg(mdl, beg, var"end", cap, cnt, row)
    return ccall(
        (:BIYOS_gethpatrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, BIYOS_index, BIYOS_index, BIYOS_offset, Ptr{BIYOS_offset}, Ptr{BIYOS_index}),
        mdl,
        beg,
        var"end",
        cap,
        cnt,
        row,
    )
end

function BIYOS_solve(mdl, res)
    return ccall(
        (:BIYOS_solve, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_model}, Ptr{Ptr{BIYOS_result}}),
        mdl,
        res,
    )
end

function BIYOS_freeres(res)
    return ccall(
        (:BIYOS_freeres, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result},),
        res,
    )
end

function BIYOS_getrestrm(res)
    return ccall(
        (:BIYOS_getrestrm, libbiyos),
        BIYOS_int,
        (Ptr{BIYOS_result},),
        res,
    )
end

function BIYOS_getresprim(res)
    return ccall(
        (:BIYOS_getresprim, libbiyos),
        BIYOS_int,
        (Ptr{BIYOS_result},),
        res,
    )
end

function BIYOS_getresdual(res)
    return ccall(
        (:BIYOS_getresdual, libbiyos),
        BIYOS_int,
        (Ptr{BIYOS_result},),
        res,
    )
end

function BIYOS_getresclm(res)
    return ccall(
        (:BIYOS_getresclm, libbiyos),
        BIYOS_int,
        (Ptr{BIYOS_result},),
        res,
    )
end

function BIYOS_getresfit(res)
    return ccall(
        (:BIYOS_getresfit, libbiyos),
        BIYOS_int,
        (Ptr{BIYOS_result},),
        res,
    )
end

function BIYOS_getresobj(res, val)
    return ccall(
        (:BIYOS_getresobj, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, Ptr{BIYOS_real}),
        res,
        val,
    )
end

function BIYOS_getresbnd(res, val)
    return ccall(
        (:BIYOS_getresbnd, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, Ptr{BIYOS_real}),
        res,
        val,
    )
end

function BIYOS_getnresnode(res)
    return ccall(
        (:BIYOS_getnresnode, libbiyos),
        BIYOS_offset,
        (Ptr{BIYOS_result},),
        res,
    )
end

function BIYOS_getresxsp(res, n, var, val)
    return ccall(
        (:BIYOS_getresxsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        res,
        n,
        var,
        val,
    )
end

function BIYOS_getresxrg(res, beg, var"end", val)
    return ccall(
        (:BIYOS_getresxrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        res,
        beg,
        var"end",
        val,
    )
end

function BIYOS_getresconmulsp(res, n, con, val)
    return ccall(
        (:BIYOS_getresconmulsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        res,
        n,
        con,
        val,
    )
end

function BIYOS_getresconmulrg(res, beg, var"end", val)
    return ccall(
        (:BIYOS_getresconmulrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        res,
        beg,
        var"end",
        val,
    )
end

function BIYOS_getresvarmulsp(res, n, var, val)
    return ccall(
        (:BIYOS_getresvarmulsp, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, BIYOS_index, Ptr{BIYOS_index}, Ptr{BIYOS_real}),
        res,
        n,
        var,
        val,
    )
end

function BIYOS_getresvarmulrg(res, beg, var"end", val)
    return ccall(
        (:BIYOS_getresvarmulrg, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, BIYOS_index, BIYOS_index, Ptr{BIYOS_real}),
        res,
        beg,
        var"end",
        val,
    )
end

function BIYOS_getnrestest(res)
    return ccall(
        (:BIYOS_getnrestest, libbiyos),
        BIYOS_index,
        (Ptr{BIYOS_result},),
        res,
    )
end

function BIYOS_getrestest(res, idx, knd, vrd, val, scale, atol, rtol, tol)
    return ccall(
        (:BIYOS_getrestest, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, BIYOS_index, Ptr{BIYOS_int}, Ptr{BIYOS_int}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_real}, Ptr{BIYOS_real}),
        res,
        idx,
        knd,
        vrd,
        val,
        scale,
        atol,
        rtol,
        tol,
    )
end

function BIYOS_getrestestname(res, idx, cap, buf, len)
    return ccall(
        (:BIYOS_getrestestname, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, BIYOS_index, Csize_t, Ptr{Cchar}, Ptr{Csize_t}),
        res,
        idx,
        cap,
        buf,
        len,
    )
end

function BIYOS_writesol(res, mdl, path)
    return ccall(
        (:BIYOS_writesol, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_result}, Ptr{BIYOS_model}, Cstring),
        res,
        mdl,
        path,
    )
end

function BIYOS_addenvldl(env, name, table, data)
    return ccall(
        (:BIYOS_addenvldl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Cstring, Ptr{BIYOS_ldl}, Ptr{Cvoid}),
        env,
        name,
        table,
        data,
    )
end

function BIYOS_delenvldl(env, name)
    return ccall(
        (:BIYOS_delenvldl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Cstring),
        env,
        name,
    )
end

function BIYOS_getenvldl(env, name, table, data)
    return ccall(
        (:BIYOS_getenvldl, libbiyos),
        BIYOS_status,
        (Ptr{BIYOS_env}, Cstring, Ptr{BIYOS_ldl}, Ptr{Ptr{Cvoid}}),
        env,
        name,
        table,
        data,
    )
end

end
