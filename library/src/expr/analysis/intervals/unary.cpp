#include "expr/analysis/intervals/unary.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/intervals/elementary.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/periodic.hpp"
#include "expr/analysis/intervals/powers.hpp"
#include "expr/graph/node.hpp"

namespace biyos
{

Interval image_of(Operator op, Real constant, Interval child) noexcept
{
    switch (op)
    {
    case Operator::Negation:
        return -child;
    case Operator::ConstantPower:
        return power(child, Interval::point(constant));
    case Operator::Exp:
        return exp(child);
    case Operator::Log:
        return log(child);
    case Operator::Sqrt:
        return sqrt(child);
    case Operator::Sin:
        return sin(child);
    case Operator::Cos:
        return cos(child);
    case Operator::Tan:
        return tan(child);
    case Operator::Abs:
        return abs(child);
    case Operator::Asin:
        return asin(child);
    case Operator::Acos:
        return acos(child);
    case Operator::Atan:
        return atan(child);
    case Operator::Sinh:
        return sinh(child);
    case Operator::Cosh:
        return cosh(child);
    case Operator::Tanh:
        return tanh(child);
    case Operator::Asinh:
        return asinh(child);
    case Operator::Acosh:
        return acosh(child);
    case Operator::Atanh:
        return atanh(child);
    case Operator::Entropy:
        return entropy(child);
    case Operator::SignPower:
        return sign_power(child, constant);
    case Operator::Erf:
        return erf(child);
    case Operator::Constant:
    case Operator::Variable:
    case Operator::Sum:
    case Operator::Product:
    case Operator::Division:
    case Operator::Power:
    case Operator::Max:
    case Operator::Min:
    case Operator::PiecewiseLinear:
    case Operator::Atan2:
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
    case Operator::And:
    case Operator::Or:
    case Operator::Not:
    case Operator::If:
        break;
    }
    return Interval::entire();
}

}
