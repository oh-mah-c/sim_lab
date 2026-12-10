// Genetics.cpp — diploid genotype services. See Genetics.hpp for the model.
#include "simlab/Genetics.hpp"
#include "simlab/Rng.hpp"
#include <algorithm>
#include <limits>
#include <map>
#include <set>

namespace simlab {
namespace {

// Same deterministic per-(world,parents,tick,locus) mixer as BiologyLaws —
// duplicated here (salt domain 16+) so genetics never consumes RNG state.
std::uint64_t gh(std::uint64_t seed, EntityId a, EntityId b, std::uint64_t tick,
                 std::uint64_t locus, std::uint64_t salt) {
    std::uint64_t h = seed ^ Rng::hash(static_cast<std::uint64_t>(a))
                    ^ Rng::hash(static_cast<std::uint64_t>(b) + 0x9E3779B9ull)
                    ^ Rng::hash(tick + 0x85EBCA6Bull)
                    ^ Rng::hash(locus + salt * 0xC2B2AE35ull);
    h ^= h >> 29; h *= 0x94D049BB133111EBull; h ^= h >> 32;
    return h;
}

bool same_prop_set(const std::vector<std::pair<PropId, std::int64_t>>& g,
                   const std::vector<DiploidLocus>& d) {
    if (g.size() != d.size()) return false;
    for (std::size_t i = 0; i < g.size(); ++i)
        if (g[i].first != d[i].prop) return false;
    return true;
}

// Prop range for normalization/clamping.
std::pair<std::int64_t, std::int64_t> prop_range(const World& w, PropId p) {
    const PropertyDef* pd = w.props.find(p);
    if (pd && pd->has_range) return {pd->lo, pd->hi};
    return {std::numeric_limits<std::int64_t>::min() / 4,
            std::numeric_limits<std::int64_t>::max() / 4};
}

}  // namespace

std::uint8_t diploid_dom(PropId p) {
    return static_cast<std::uint8_t>((static_cast<std::uint64_t>(p) * 2654435761ull) % 3);
}

DiploidView diploid_view(const Entity& e) {
    DiploidView v; v.owner = &e;
    if (same_prop_set(e.genome.loci, e.diploid.loci)) {
        v.loci = e.diploid.loci;
        return v;
    }
    // legacy/homozygous fallback: every expressed allele is both alleles
    v.loci.reserve(e.genome.loci.size());
    for (const auto& [p, a] : e.genome.loci)
        v.loci.push_back({p, a, a, diploid_dom(p)});
    return v;
}

std::int64_t express_locus(const World& w, const DiploidLocus& l) {
    std::int64_t v;
    switch (l.dom % 3) {
        case 1: v = l.a; break;
        case 2: v = l.b; break;
        default: v = (l.a + l.b) / 2; break;   // additive
    }
    const auto [lo, hi] = prop_range(w, l.prop);
    return std::clamp<std::int64_t>(v, lo, hi);
}

void ensure_diploid(Entity& e) {
    if (e.genome.loci.empty() || !e.diploid.loci.empty()) return;
    if (same_prop_set(e.genome.loci, e.diploid.loci)) return;
    e.diploid.loci.clear();
    e.diploid.loci.reserve(e.genome.loci.size());
    for (const auto& [p, a] : e.genome.loci)
        e.diploid.loci.push_back({p, a, a, diploid_dom(p)});
}

std::int64_t genetic_distance_permille(const World& w,
                                        const std::vector<DiploidLocus>& a,
                                        const std::vector<DiploidLocus>& b) {
    if (a.empty() && b.empty()) return 0;
    // union alignment: loci present on only one side count as fully divergent
    std::size_t i = 0, j = 0;
    std::int64_t set_diff = 0, shared = 0, div_sum = 0;
    while (i < a.size() || j < b.size()) {
        if (j >= b.size() || (i < a.size() && a[i].prop < b[j].prop)) {
            ++set_diff; ++i;
        } else if (i >= a.size() || b[j].prop < a[i].prop) {
            ++set_diff; ++j;
        } else {
            ++shared;
            const auto [lo, hi] = prop_range(w, a[i].prop);
            const std::int64_t span = std::max<std::int64_t>(1, hi - lo);
            const std::int64_t d01 = std::llabs(a[i].a - b[j].a);
            const std::int64_t d02 = std::llabs(a[i].a - b[j].b);
            const std::int64_t d11 = std::llabs(a[i].b - b[j].a);
            const std::int64_t d12 = std::llabs(a[i].b - b[j].b);
            const std::int64_t d = std::min(std::min(d01, d02), std::min(d11, d12));
            div_sum += std::min<std::int64_t>(1000, d * 1000 / span);
            ++i; ++j;
        }
    }
    const std::int64_t uni = std::max<std::int64_t>(1,
        static_cast<std::int64_t>(a.size() + b.size() - shared));
    const std::int64_t set_p = set_diff * 1000 / uni;          // 0..1000
    const std::int64_t all_p = shared + set_diff;
    const std::int64_t div_p = all_p ? div_sum * shared / all_p : 0;
    // Either divergence signal alone can isolate a pairing: a wholly
    // different locus schema (set_p) or saturated allele divergence (div_p)
    // both mean "different species". Take the stronger signal.
    return std::max(set_p, div_p);
}

namespace {

std::int64_t kinship_rec(const World& w, EntityId a, EntityId b, int depth,
                         std::map<std::pair<EntityId, EntityId>, std::int64_t>& memo) {
    if (a == b) return 500;                    // self kinship = 0.5
    if (depth <= 0 || a == kNoEntity || b == kNoEntity) return 0;
    const auto key = std::minmax(a, b);
    const auto it = memo.find(key);
    if (it != memo.end()) return it->second;
    // Expand whichever side has parents (founders expand through the
    // other operand — kinship is symmetric).
    auto parents_of = [&](EntityId x, EntityId out[2]) {
        int n = 0;
        for (const Relation& r : w.relations_of(x, "parent_of"))
            if (r.b == x && n < 2) out[n++] = r.a;
        return n;
    };
    EntityId pa[2]; const int np = parents_of(a, pa);
    std::int64_t v = 0;
    if (np > 0) {
        std::int64_t sum = 0;
        for (int i = 0; i < np; ++i)
            sum += kinship_rec(w, pa[i], b, depth - 1, memo);
        v = sum / np;                            // each parent contributes 1/n
    } else {
        EntityId pb[2]; const int nq = parents_of(b, pb);
        if (nq > 0) {
            std::int64_t sum = 0;
            for (int i = 0; i < nq; ++i)
                sum += kinship_rec(w, a, pb[i], depth - 1, memo);
            v = sum / nq;
        }
    }
    memo[key] = v;
    return v;
}

}  // namespace

std::int64_t inbreeding_permille(const World& w, EntityId a, EntityId b, int depth) {
    std::map<std::pair<EntityId, EntityId>, std::int64_t> memo;
    return kinship_rec(w, a, b, depth, memo);
}

std::int64_t child_inbreeding_permille(const World& w, EntityId parent_a,
                                       EntityId parent_b) {
    return inbreeding_permille(w, parent_a, parent_b, 8);
}

namespace {

// Mutate one gamete allele (same rule as BiologyLaws::inherit_allele).
std::int64_t mutate_allele(const World& w, EntityId a, EntityId b,
                           std::uint64_t tick, PropId pid, int64_t allele,
                           int64_t mutation_rate, std::uint64_t salt) {
    if (mutation_rate <= 0) return allele;
    const std::uint64_t hm = gh(w.world_seed, a, b, tick, pid, salt);
    if (hm % 1000 >= static_cast<std::uint64_t>(mutation_rate)) return allele;
    // mutation: small hash-derived step — declared range when present,
    // else ±50 around the allele (same rule the haploid inherit used).
    const PropertyDef* pd = w.props.find(pid);
    const std::int64_t lo = pd && pd->has_range ? pd->lo : allele - 50;
    const std::int64_t hi = pd && pd->has_range ? pd->hi : allele + 50;
    const std::int64_t span = std::max<std::int64_t>(1, hi - lo);
    const std::int64_t step = std::max<std::int64_t>(1, span / 20);
    const std::uint64_t hd = gh(w.world_seed, a, b, tick, pid, salt + 1);
    const std::int64_t delta = static_cast<std::int64_t>(hd % (2 * step + 1)) - step;
    return std::clamp<std::int64_t>(allele + delta, lo, hi);
}

// Pick one allele from a parent's locus (Mendelian segregation, salted).
std::int64_t gamete(const World& w, EntityId a, EntityId b,
                    const DiploidLocus& l,
                    std::uint64_t tick, std::size_t idx, int64_t mut,
                    std::uint64_t salt) {
    const std::uint64_t h = gh(w.world_seed, a, b, tick,
                               static_cast<std::uint64_t>(idx) + salt * 977,
                               salt * 3 + 1);
    std::int64_t allele = (h & 1) ? l.b : l.a;
    return mutate_allele(w, a, b, tick, l.prop, allele, mut, salt * 5 + 11);
}

}  // namespace

ChildGenetics breed_child(const World& w, const Entity& a, const Entity& b,
                          std::uint64_t tick, std::int64_t mutation_rate,
                          int clutch) {
    ChildGenetics out;
    const DiploidView va = diploid_view(a), vb = diploid_view(b);

    // union locus set (lab crosses of divergent species carry BOTH schemas;
    // a locus found on only one side is contributed homozygously by it)
    std::vector<DiploidLocus> uni;
    uni.reserve(std::max(va.loci.size(), vb.loci.size()));
    std::size_t i = 0, j = 0;
    while (i < va.loci.size() || j < vb.loci.size()) {
        if (j >= vb.loci.size() || (i < va.loci.size() && va.loci[i].prop < vb.loci[j].prop)) {
            uni.push_back(va.loci[i++]);
        } else if (i >= va.loci.size() || vb.loci[j].prop < va.loci[i].prop) {
            uni.push_back(vb.loci[j++]);
        } else {
            const DiploidLocus& x = va.loci[i];
            const DiploidLocus& y = vb.loci[j];
            uni.push_back({x.prop,
                gamete(w, a.id, b.id, x, tick, i, mutation_rate, 21 + clutch),
                gamete(w, a.id, b.id, y, tick, j, mutation_rate, 21 + clutch),
                diploid_dom(x.prop)});
            ++i; ++j;
        }
    }
    // single-parent loci: homozygous contribution (mutated once)
    auto has_prop = [](const std::vector<DiploidLocus>& v, PropId p) {
        return std::any_of(v.begin(), v.end(),
                           [&](const DiploidLocus& l) { return l.prop == p; });
    };
    for (DiploidLocus& l : uni) {
        const bool in_a = has_prop(va.loci, l.prop);
        const bool in_b = has_prop(vb.loci, l.prop);
        if (in_a != in_b) {
            const std::uint64_t salt = in_a ? 31 + clutch : 37 + clutch;
            l.a = mutate_allele(w, a.id, b.id, tick, l.prop, l.a, mutation_rate, salt);
            l.b = l.a; l.dom = diploid_dom(l.prop);
        }
    }

    out.diploid.loci = uni;
    for (const DiploidLocus& l : uni)
        out.genome.set(l.prop, express_locus(w, l));

    // distance: worst-case pairing across the two parental views
    out.distance = genetic_distance_permille(w, va.loci, vb.loci);
    out.inbreeding = child_inbreeding_permille(w, a.id, b.id);
    out.sterile = out.distance >= kGenDistFertile && out.distance < kGenDistSterile;
    out.vigor = out.distance >= kGenDistVigorLo && out.distance < kGenDistFertile &&
                out.inbreeding < 250;
    if (out.sterile) out.note = "sterile hybrid (distance " +
        std::to_string(out.distance) + ")";
    else if (out.vigor) out.note = "hybrid vigor (distance " +
        std::to_string(out.distance) + ")";
    else if (out.distance >= kGenDistSterile) out.note = "reproductively isolated";
    return out;
}

}  // namespace simlab
