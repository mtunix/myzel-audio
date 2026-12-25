#include "dsp/character/ShapeTable.h"

#include <numbers>

namespace basalt::dsp::character
{

const ShapeTable& warmTable()
{
    static const ShapeTable table (20, [] (double x)
    {
        const auto f = std::tanh (x), slope = 1.0 - f * f;
        return ShapeTable::Knot { f, slope, -2.0 * f * slope };
    });
    return table;
}

const ShapeTable& edgeTable()
{
    static const ShapeTable table (12, [] (double u)
    {
        constexpr auto k = edgeHardness;
        const auto s = std::tanh (k);
        const auto logCosh = [] (double x)
        {
            const auto m = std::abs (x);
            return m + std::log1p (std::exp (-2.0 * m)) - std::numbers::ln2;
        };

        const auto up = k * (u / s + 1.0), down = k * (u / s - 1.0);
        const auto tUp = std::tanh (up), tDown = std::tanh (down);
        return ShapeTable::Knot { (logCosh (up) - logCosh (down)) / (2.0 * k),
                                  (tUp - tDown) / (2.0 * s),
                                  k * ((1.0 - tUp * tUp) - (1.0 - tDown * tDown)) / (2.0 * s * s) };
    });
    return table;
}

} // namespace basalt::dsp::character
