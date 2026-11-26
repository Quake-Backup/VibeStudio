#pragma once

#include "qmg/layout.hpp"
#include "qmg/semantic_plan.hpp"

#include <atomic>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace qmg {

// SlopStudio: thrown when the caller's cancel flag (PipelineOptions::cancel) is set between two
// steps of generation. Nothing partial is returned.
class GenerationCancelled : public std::runtime_error {
  public:
    GenerationCancelled() : std::runtime_error("generation was cancelled") {}
};

// SlopStudio: throws GenerationCancelled when `cancel` is given and set.
inline void throw_if_cancelled(const std::atomic_bool *cancel) {
    if (cancel != nullptr && cancel->load(std::memory_order_relaxed))
        throw GenerationCancelled{};
}

class LayoutGenerator {
  public:
    // SlopStudio: `cancel`, when given, is checked before each candidate.
    [[nodiscard]] std::vector<Layout> generate_candidates(const PromptSpec &spec, const SemanticPlan &semantic_plan,
                                                          std::size_t count,
                                                          const std::atomic_bool *cancel = nullptr) const;

  private:
    [[nodiscard]] Layout generate_one(const PromptSpec &spec, const SemanticPlan &semantic_plan,
                                      std::uint64_t candidate_seed) const;
};

} // namespace qmg
