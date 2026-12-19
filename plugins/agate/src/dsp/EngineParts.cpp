#include "dsp/engine/Engine.h"

// The real areas behind the engine's interfaces (INTERFACES.md): the player's kernels, the voice DSP,
// a port on the process-wide loader pool and Flex's stretchers.

namespace agate::engine
{

EngineParts makeEngineParts()
{
    EngineParts parts;
    parts.players = player::makePlayerFactory();
    parts.voices = voice::makeVoiceFactory();
    parts.stream = stream::makeStreamPort();
    parts.flex = flex::makeFactory();
    return parts;
}

} // namespace agate::engine
