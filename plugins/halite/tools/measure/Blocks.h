#pragma once

// HaliteMeasure blocks (src/dsp/blocks/NOTES.md, Finding the edges): the scan as the plugin makes it, the chain's own
// history of each recording into findBlocks (), against the labels, an energy edge read from the audio and the live
// detector; and offline renders of one voice for listening.
namespace halite::blockmeasure
{

/** `HaliteMeasure blocks …`: argv from the word after "blocks" on. The exit code. */
int run (int argc, char** argv);

} // namespace halite::blockmeasure
