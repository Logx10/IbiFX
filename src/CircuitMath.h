#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace circuit
{
using Voltages = std::array<double, 4>;
using Matrix = std::array<Voltages, 4>;

inline bool solveLinear(Matrix& matrix, Voltages& residual)
{
    for (std::size_t column = 0; column < residual.size(); ++column)
    {
        std::size_t pivot = column;
        for (std::size_t row = column + 1; row < residual.size(); ++row)
            if (std::abs(matrix[row][column]) > std::abs(matrix[pivot][column])) pivot = row;
        if (std::abs(matrix[pivot][column]) < 1e-14) return false;
        std::swap(matrix[column], matrix[pivot]);
        std::swap(residual[column], residual[pivot]);

        for (std::size_t row = column + 1; row < residual.size(); ++row)
        {
            const double scale = matrix[row][column] / matrix[column][column];
            for (std::size_t j = column + 1; j < residual.size(); ++j)
                matrix[row][j] -= scale * matrix[column][j];
            residual[row] -= scale * residual[column];
        }
    }
    for (std::size_t row = residual.size(); row-- > 0;)
    {
        for (std::size_t column = row + 1; column < residual.size(); ++column)
            residual[row] -= matrix[row][column] * residual[column];
        residual[row] /= matrix[row][row];
    }
    return true;
}
}
