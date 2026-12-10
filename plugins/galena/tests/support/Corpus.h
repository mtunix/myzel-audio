#pragma once

// The committed corpus excerpts (tests/corpus: excerpts.tsv and the FLAC files; PLAN.md, Test
// material), read for the ceiling and residue gates, the goldens and the listening kit.

#include "support/Signals.h"

#include <optional>
#include <string>
#include <vector>

namespace galena::measure
{

struct Excerpt
{
    std::string name, category;
    double rate = 0.0;
    Channels audio;     // one or two channels, as recorded
};

/** tests/corpus in the source tree, when the build says where it is; empty otherwise. */
std::string defaultCorpusDir();

/** tests/golden in the source tree, when the build says where it is; empty otherwise. */
std::string defaultGoldenDir();

/** The excerpts listed in `dir`/excerpts.tsv, in its order. */
std::vector<std::string> excerptNames (const std::string& dir);

/** `dir`/`name`.flac with its category from excerpts.tsv; nullopt if it cannot be read. */
std::optional<Excerpt> loadExcerpt (const std::string& dir, const std::string& name);

/** Every excerpt of `dir` (or the default), two channels each (mono repeated); throws if one cannot be read. */
std::vector<Excerpt> loadCorpus (const std::string& dir);

} // namespace galena::measure
