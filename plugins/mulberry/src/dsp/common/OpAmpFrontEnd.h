#pragma once

#include <algorithm>
#include <cmath>

namespace mulberry::dsp
{

/**
    The op-amp front end of the electronic machines that convert (Rack, Delta): transparent until
    its rails at +-a, the Padé clip's residual a clip(x/a) - x antialiased to first order (ADAA),
    as Clean's record stage.
*/
class OpAmpFrontEnd
{
public:
    void reset() noexcept { previousIn = previousIntegral = 0.0; }

    double process (double x, double a) noexcept
    {
        const auto dx = x - previousIn;
        double residual;
        if (std::abs (dx) > 1.0e-5)
        {
            const auto integral = residualIntegral (x, a);
            residual = (integral - previousIntegral) / dx;
            previousIntegral = integral;
        }
        else
        {
            const auto mid = 0.5 * (x + previousIn);
            residual = clip (mid, a) - mid;
            previousIntegral = residualIntegral (x, a);
        }
        previousIn = x;
        return std::clamp (x + residual, -a, a);
    }

    static double clip (double x, double a) noexcept
    {
        const auto u = std::clamp (x / a, -3.0, 3.0);
        return a * u * (27.0 + u * u) / (27.0 + 9.0 * u * u);
    }

    /** Antiderivative of the residual a clip(x/a) - x. */
    static double residualIntegral (double x, double a) noexcept
    {
        const auto u = x / a;
        const auto au = std::abs (u);
        if (au <= 3.0)
            return a * a * (u * u / 18.0 + (4.0 / 3.0) * std::log1p (u * u / 3.0)) - 0.5 * x * x;
        const auto edge = a * a * (9.0 / 18.0 + (4.0 / 3.0) * std::log1p (3.0));
        return edge + a * a * (au - 3.0) - 0.5 * x * x;
    }

private:
    double previousIn = 0.0, previousIntegral = 0.0;
};

} // namespace mulberry::dsp
