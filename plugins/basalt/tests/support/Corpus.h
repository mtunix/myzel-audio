#pragma once

// The committed corpus excerpts (tests/corpus: excerpts.tsv and the FLAC files; PLAN.md, Test
// material), read for the corpus gate and the stereo gate's 10 s excerpt.

#include "support/Signals.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace basalt::measure
{

struct Excerpt
{
    std::string name, category;
    double rate = 0.0;
    Channels audio;     // one or two channels, as recorded
};

/** tests/corpus in the source tree, when the build says where it is; empty otherwise. */
std::string defaultCorpusDir();

/** The excerpts listed in `dir`/excerpts.tsv, in its order. */
std::vector<std::string> excerptNames (const std::string& dir);

/** One 8 s passage of the full tier (tools/corpus/README.md), or several short takes joined up to it. */
struct Passage
{
    std::string id, category;
    std::string recording;                                  // the song, take or speaker: tune and held-out split on it
    bool heldOut = false;
    std::vector<std::pair<std::string, double>> files;      // each file with the second it starts at
};

/** $BASALT_CORPUS_DIR, or ~/.cache/myzel/basalt-corpus. */
std::string fullCorpusDir();

/**
    The full tier's passages by a fixed rule: each recording's quarters give up to three windows of
    8 s; speech takes are joined in order. A recording is held out by its name's hash, and never when
    a committed excerpt comes from it. Empty when the tier is not fetched.
*/
std::vector<Passage> fullPassages (const std::string& dir, const std::string& excerptsDir);

std::optional<Excerpt> loadPassage (const std::string& dir, const Passage&);

/** `dir`/`name`.flac with its category from excerpts.tsv; nullopt if it cannot be read. */
std::optional<Excerpt> loadExcerpt (const std::string& dir, const std::string& name);

} // namespace basalt::measure
