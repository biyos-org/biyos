from enum import IntEnum


class Termination(IntEnum):
    """Why a solve stopped, as ``BIYOS_TRM_`` numbers it.

    The numbers are grouped by hundreds: 100 to 199 solved, 200 to 299
    stopped early by a limit or by the user, 300 to 399 infeasibility or
    unboundedness detected, 400 to 499 no progress.

    Attributes
    ----------
    NONE
        No solve has ended, or one stopped at a point where a convergence
        test fails, or a tree search ended with no incumbent and a node
        the method could not settle, or a model with integers was not
        searched because the bounds of a variable cross.
    OPTIMAL
        A global optimum was found and proved, with ``Claim.GLOBAL``.
    LOCAL
        A local solution: every convergence test held at its tolerance,
        and the solve did not prove the point global.
    NEAR_LOCAL
        Every convergence test held at its relaxed tolerance only.
    ITERATION_LIMIT
        The iteration limit was reached.
    TIME_LIMIT
        The wall time limit was reached.
    CPU_LIMIT
        The CPU time limit was reached.
    EVALUATION_LIMIT
        The limit on function evaluations was reached.
    STOP
        The user asked the solve to stop, as ``Env.interrupt`` does.
    NODE_LIMIT
        The node limit of a tree search was reached.
    INFEASIBLE
        The model is infeasible, as far as the claim says: the whole of it
        under ``Claim.GLOBAL``, near the solve's last point under
        ``Claim.LOCAL``. After a tree search, no point meets the constraints
        even within their tolerances. The dual status says whether a
        certificate comes with it.
    LOCALLY_INFEASIBLE
        The solve reached a local minimum of the infeasibility that is not
        zero, or every node a tree search did not split ended infeasible
        and one at least without a proof. Nothing proves the model
        infeasible.
    UNBOUNDED
        The objective is unbounded below on the feasible set.
    SLOW
        Progress stalled before the convergence tests held.
    NUMERIC
        Numerical difficulties kept the solve from going on.
    """

    NONE = 0
    OPTIMAL = 101
    LOCAL = 102
    NEAR_LOCAL = 103
    ITERATION_LIMIT = 201
    TIME_LIMIT = 202
    CPU_LIMIT = 203
    EVALUATION_LIMIT = 204
    STOP = 205
    NODE_LIMIT = 206
    INFEASIBLE = 301
    LOCALLY_INFEASIBLE = 302
    UNBOUNDED = 303
    SLOW = 401
    NUMERIC = 402


class ResultStatus(IntEnum):
    """What a returned point is, as ``BIYOS_RES_`` numbers it.

    For the dual point, feasible means feasible for the dual problem.

    Attributes
    ----------
    NONE
        No point is returned, and its values read as NaN.
    FEASIBLE
        The point is feasible.
    NEAR_FEASIBLE
        The point is feasible only at the relaxed tolerance.
    INFEASIBLE
        The point is infeasible.
    CERTIFICATE
        The point is a certificate of infeasibility: a primal one for the
        dual problem, a dual one for the primal problem. The claim says
        whether it proves the whole problem infeasible.
    NEAR_CERTIFICATE
        The point is a certificate only at the relaxed tolerance.
    UNKNOWN
        A point is returned, and nothing is known of it.
    """

    NONE = 0
    FEASIBLE = 1
    NEAR_FEASIBLE = 2
    INFEASIBLE = 3
    CERTIFICATE = 4
    NEAR_CERTIFICATE = 5
    UNKNOWN = 6


class Claim(IntEnum):
    """What a solve proved, as ``BIYOS_CLM_`` numbers it.

    Attributes
    ----------
    NONE
        Nothing is proved.
    LOCAL
        What the termination says holds near the returned point. After a
        limit, the returned point is a local solution.
    GLOBAL
        What the termination says holds for the whole model.
    """

    NONE = 0
    LOCAL = 1
    GLOBAL = 2


class Fit(IntEnum):
    """Whether an answer fits the model as given, as ``BIYOS_FIT_`` numbers it.

    The model as given is the model without its tolerances.

    Attributes
    ----------
    NONE
        The result has no point, the model has no binary or integer
        variable, or the fit is not known.
    EXACT
        The point returned meets every bound and constraint, up to the
        rounding of the numbers the model holds.
    TOLERANCE
        With the integers of the answer, no value of the other variables
        meets every bound and constraint: the answer exists only within
        the tolerances.
    """

    NONE = 0
    EXACT = 1
    TOLERANCE = 2
