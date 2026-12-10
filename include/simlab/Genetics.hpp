// Genetics.hpp — diploid genotype services (Mendelian segregation,
// dominance expression, genetic distance, inbreeding coefficient,
// hybrid vigor / sterile-hybrid tiers).
//
// All arithmetic is integer/fixed-point and driven by heredity_hash-style
// deterministic mixing — no RNG stream state, so predict() stays pure and
// clone-safe (plan_multi speculation sees identical outcomes).
#pragma once

#include "simlab/Entity.hpp"
#include "simlab/World.hpp"
#include <cstdint>
#include <vector>

namespace simlab {

// Effective diploid view of an entity: its real DiploidGenome when it covers
// exactly the Genome locus set, otherwise a synthesized HOMOZYGOUS view
// ({allele, allele} per locus) — legacy haploid entities behave as fully
// inbred lines, which is the correct degenerate case.
struct DiploidView {
    const Entity* owner = nullptr;
    std::vector<DiploidLocus> loci;    // sorted by prop (may be union for lab)
};

DiploidView diploid_view(const Entity& e);

// Stable dominance mode for a locus: 0 additive, 1 A-dom, 2 B-dom.
std::uint8_t diploid_dom(PropId p);

// Express one diploid locus into its haploid allele (clamped to the prop's
// declared range when present).
std::int64_t express_locus(const World& w, const DiploidLocus& l);

// Fill e.diploid from e.genome when the entity has loci but no diploid layer
// (spawn-apply bootstrap: founders, influx migrants, studio packs).
void ensure_diploid(Entity& e);

// Permille genetic distance (0..1000) between two aligned locus sets.
// set_diff: fraction of loci present on only one side (speciation signal).
// allele_div: mean per-locus minimum allele divergence normalized by range.
std::int64_t genetic_distance_permille(const World& w,
                                        const std::vector<DiploidLocus>& a,
                                        const std::vector<DiploidLocus>& b);

// Kinship coefficient between two entities in permille (0..500), computed
// over `parent_of` relations up to `depth` generations. Dead/reaped
// ancestors still count — relations are World Truth records.
std::int64_t inbreeding_permille(const World& w, EntityId a, EntityId b,
                                 int depth = 8);

// Inbreeding coefficient F of a child = kinship of its two parents.
std::int64_t child_inbreeding_permille(const World& w, EntityId parent_a,
                                       EntityId parent_b);

// Result of one Mendelian breeding computation.
struct ChildGenetics {
    Genome genome;                 // expressed (haploid) loci
    DiploidGenome diploid;          // hidden genotype
    std::int64_t distance = 0;     // permille vs parents (max of the pair view)
    std::int64_t inbreeding = 0;   // F permille (kinship of parents)
    bool sterile = false;          // hybrid-zone or forced-sterile flag
    bool vigor = false;            // heterosis bonus applies
    std::string note;
};

// Segregate gametes, mutate, express. `lab` relaxes nothing here — gating
// is the caller's job; this only computes genetics. `clutch` salts the
// heredity hash so a multi-offspring litter is not N identical clones.
ChildGenetics breed_child(const World& w, const Entity& a, const Entity& b,
                          std::uint64_t tick, std::int64_t mutation_rate,
                          int clutch = 0);

// Compatibility tiers (permille distance):
//   < kGenDistFertile        -> normal fertile offspring
//   [kGenDistFertile, kGenDistSterile) -> sterile F1 hybrid (fertility 0)
//   >= kGenDistSterile       -> reproductive isolation (natural mating fails)
constexpr std::int64_t kGenDistFertile = 400;
constexpr std::int64_t kGenDistSterile = 750;
// Heterosis window: distinct-but-compatible parents grant a bounded vigor
// bonus to F1 (outcrossing, not clones).
constexpr std::int64_t kGenDistVigorLo = 120;

}  // namespace simlab
