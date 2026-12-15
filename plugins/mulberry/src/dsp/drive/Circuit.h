#pragma once

/** The Drive circuits, apart from their fits, so MachineInfo can name each machine's. JUCE-free. */
namespace mulberry::dsp::drive
{

/** Umber's circuits the stage is fitted to. Never reorder: the tables are in this order. */
enum class Circuit
{
    desk = 0,
    classA,
    valve
};

inline constexpr int numCircuits = 3;

inline const char* circuitName (Circuit c) noexcept
{
    constexpr const char* names[] { "desk", "classa", "valve" };
    return names[(int) c];
}

/** The name users see (the Circuit parameter's choices, the UI). */
inline const char* circuitLabel (Circuit c) noexcept
{
    constexpr const char* labels[] { "Desk", "Class A", "Valve" };
    return labels[(int) c];
}

} // namespace mulberry::dsp::drive
