#include "ui/DisplayScales.h"

#include <cmath>

namespace basalt::ui
{

namespace
{
    std::int64_t floorDiv (std::int64_t a, std::int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
    std::int64_t ceilDiv (std::int64_t a, std::int64_t b) { return -floorDiv (-a, b); }
}

ColumnMap ColumnMap::make (float seconds, double recordsPerSecond, int columns)
{
    ColumnMap m;
    m.columns = std::max (1, columns);
    m.span = std::max<std::int64_t> (1, (std::int64_t) std::llround (seconds * recordsPerSecond));
    m.minRecords = std::max (1, (int) std::lround (envelopeSeconds * recordsPerSecond));
    return m;
}

std::int64_t ColumnMap::columnOf (std::int64_t record) const noexcept
{
    return floorDiv (record * columns, span);
}

std::int64_t ColumnMap::firstRecordOf (std::int64_t column) const noexcept
{
    return ceilDiv (column * span, columns);
}

std::pair<std::int64_t, std::int64_t> ColumnMap::recordsOf (std::int64_t column) const noexcept
{
    const auto a = firstRecordOf (column), b = firstRecordOf (column + 1);
    return { std::min (a, b - minRecords), b };
}

float toDb (double linear) noexcept
{
    return linear > 1.0e-5 ? (float) (20.0 * std::log10 (linear)) : floorDb;
}

float powerToDb (double meanSquare) noexcept
{
    return meanSquare > 1.0e-10 ? (float) (10.0 * std::log10 (meanSquare)) : floorDb;
}

} // namespace basalt::ui
