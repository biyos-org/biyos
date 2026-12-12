#include "linalg/backward.hpp"

#include "linalg/matrix.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace bench
{

namespace
{

double largest(std::span<const double> values)
{
    double most = 0.0;
    for (const double v : values)
    {
        const double size = std::abs(v);
        if (std::isnan(size))
        {
            return size;
        }
        most = (std::max)(most, size);
    }
    return most;
}

}

double backward_of(const Matrix &matrix, std::span<const double> b, std::span<const double> x)
{
    std::vector<double> residual = product(matrix, x);
    for (std::size_t i = 0; i < residual.size(); ++i)
    {
        residual[i] = b[i] - residual[i];
    }
    const std::vector<double> ones(x.size(), 1.0);
    const double a_norm = largest(magnitude(matrix, ones));
    const double denominator = a_norm * largest(x) + largest(b);
    return largest(residual) / denominator;
}

}
