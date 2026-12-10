// BiologyLaws.cpp — Phase 7: biological evolution core (TODO §8.4/§12.1).
//
// One generic action: "reproduce" — actor + one partner.
//
// Compatibility is STRUCTURAL, never nominal: both parents must be living
// organisms carrying genomes with the SAME kind_name and the SAME sorted
// locus set. No species table is consulted — two populations can only cross
// if their heredity schemas happen to match.
//
// Gates (all property-driven, all recorded as Conditions on failure):
//   maturity  — `age` >= `adult_age` (default kDefaultAdultAge ticks)
//   fertility — `fertility` > 0 permille on BOTH parents
//   hunger    — actor `hunger` < 900 when the prop exists (a starving parent
//               does not reproduce; this is the selection pressure, not a rule)
//   reach     — partner inside the actor's `reach`
//   energy    — actor pays `reproduction_cost` milliJ (or ctx force)
//
// Heredity: each locus picks ONE parent's allele. The choice is a pure hash
// of (world seed, parent ids, clock tick, locus index) — deterministic,
// clone-safe (plan_multi speculation sees the same outcome), and uses no RNG
// stream state. Mutation fires at the actor's `mutation_rate` permille; the
// delta is a small hash-derived step clamped to the property's declared
// range. Expression is identity for numeric traits: allele == prop value.
//
// Nothing here names a species, a trait, or a "good" allele. If the
// environment rewards a variant, the variant's carriers simply leave more
// descendants — that is the whole mechanism.

#include "simlab/Laws.hpp"
#include "simlab/World.hpp"
#include "simlab/Species.hpp"
#include "simlab/Genetics.hpp"
#include "simlab/Rng.hpp"
#include <algorithm>

namespace simlab {
namespace {

constexpr std::int64_t kDefaultReach = 64;
constexpr std::int64_t kDefaultAdultAge = 100;    // ticks
constexpr std::int64_t kDefaultMutationRate = 25; // permille per locus
constexpr std::int64_t kDefaultReproCooldown = 200; // ticks between offspring
constexpr std::int64_t kFertilityMin = 1;         // permille — must be > 0
// Parental budget (mass/energy conservation): the litter's energy is
// split EXACTLY across the parents — each pays half of the offspring's
// `birth_energy` reserve (species prop, default kChildInitEnergy milliJ),
// the child is spawned WITH that reserve. No energy is created or
// destroyed. A parent that cannot pay, or is too hungry to gestate,
// fails physically — scarcity stops births through the same laws as
// everything else, never through a population cap.
constexpr std::int64_t kChildInitEnergy = 40000;  // milliJ in the newborn
constexpr std::int64_t kParentHungerCost = 300;   // permille hunger per birth
constexpr std::int64_t kParentThirstCost = 150;   // permille thirst per birth
constexpr std::int64_t kParentHungerMax = 500;    // permille — above = too hungry

PropId prop_id(const World& w, const char* name) {
    static thread_local LitPidCache c_;
    return c_.get(w.props, name);
}

bool prop_bool(const World& w, const Entity& e, PropId p) {
    const Value* v = w.prop_of(e, p);
    return v && ((v->type == ValType::Boolean && v->b) ||
                 (v->type == ValType::Integer && v->i != 0));
}

void set_change(PredictionResult& r, EntityId id, PropId prop,
                std::int64_t before, std::int64_t after) {
    StateChange ch;
    ch.entity = id; ch.prop = prop; ch.had_before = true;
    ch.before = Value::integer(before);
    ch.after = Value::integer(after);
    r.changes.push_back(ch);
}

void add_cond(PredictionResult& r, const char* what, std::int64_t actual,
              std::int64_t required) {
    Condition c; c.what = what; c.actual = actual; c.required = required;
    c.met = actual >= required;
    r.conditions.push_back(std::move(c));
}

bool in_reach(const World& w, const Entity& actor, const Entity& target,
              PropId reach_pid, PredictionResult* r) {
    const std::int64_t reach = reach_pid != kNoProp
        ? w.prop_int(actor, reach_pid, kDefaultReach) : kDefaultReach;
    const std::int64_t d2 = dist2(actor.pos, target.pos);
    if (r) {
        std::int64_t d = 0;
        while (d * d < d2) ++d;
        add_cond(*r, "reach", reach, d);
    }
    return d2 <= reach * reach;
}

// Same heredity schema? Sorted locus PropId sets must match exactly for
// NATURAL mating — recombination aligns loci by PropId, and a divergent
// schema is a different species (lab cross-breeding is the only path that
// unions two schemas; see World::cross_breed).
bool compatible_genomes(const Entity& a, const Entity& b) {
    if (a.genome.loci.empty() || b.genome.loci.empty()) return false;
    if (a.genome.loci.size() != b.genome.loci.size()) return false;
    for (std::size_t i = 0; i < a.genome.loci.size(); ++i)
        if (a.genome.loci[i].first != b.genome.loci[i].first) return false;
    return true;
}

// Deterministic per-(world,parents,tick,locus) hash — no RNG state consumed,
// so predict() is pure and clone-safe.
std::uint64_t heredity_hash(std::uint64_t seed, EntityId a, EntityId b,
                            std::uint64_t tick, std::uint64_t locus,
                            std::uint64_t salt) {
    std::uint64_t h = seed ^ Rng::hash(static_cast<std::uint64_t>(a))
                    ^ Rng::hash(static_cast<std::uint64_t>(b) + 0x9E3779B9ull)
                    ^ Rng::hash(tick + 0x85EBCA6Bull)
                    ^ Rng::hash(locus + salt * 0xC2B2AE35ull);
    h ^= h >> 29; h *= 0x94D049BB133111EBull; h ^= h >> 32;
    return h;
}

}  // namespace

LawId BiologyModel::id() const { return 7; }

bool BiologyModel::supports(const World& w, const InteractionContext& ctx) const {
    (void)w;
    if (ctx.targets.size() != 1) return false;
    const std::string& a = ctx.parameters.action;
    return a == "reproduce" || a == "sow" || a == "irrigate";
}

// ---- Phase 18: cultivation -----------------------------------------------
// `sow` — actor + one propagule (an entity carrying `sprout_target`, i.e.
// a seed that already knows what it becomes). The seed is consumed and the
// declared species sprouts at the actor's feet as a `cultivated` crop with
// `growth` 0 — it fruits only after `growth_ticks` of drift (World.cpp).
// `irrigate` — actor + one fruiting plant, requires standing water within
// reach of the plant (the channel/haul constraint is geography, not a
// tech flag); grants `irrigation_credit` ticks of watered soil.
namespace {

constexpr std::int64_t kSowCost = 60;        // milliJ
constexpr std::int64_t kIrrigateCost = 40;
constexpr std::int64_t kIrrigateCredit = 2000; // watered-soil ticks granted
constexpr std::int64_t kIrrigateWaterScan = 6; // cells around the plant

PredictionResult predict_sow(const World& w, const InteractionContext& ctx) {
    PredictionResult r; r.law = 7; r.law_name = "biology.cultivation";
    const Entity* actor = w.find(ctx.actor);
    const Entity* seed = w.find(ctx.targets.front());
    if (!actor || !actor->alive) { r.failure = "no living actor"; return r; }
    if (!seed || !seed->alive) { r.failure = "no living seed"; return r; }
    const PropId contained = prop_id(w, "contained");
    if (contained != kNoProp && prop_bool(w, *actor, contained)) {
        r.failure = "actor is contained"; return r;
    }
    const PropId p_target = prop_id(w, "sprout_target");
    const Value* tv = p_target != kNoProp ? w.prop_of(*seed, p_target) : nullptr;
    if (!tv || tv->type != ValType::Text || tv->s.empty()) {
        r.failure = "target is not a propagule (no sprout_target)"; return r;
    }
    const PropId reach_p = prop_id(w, "reach");
    if (!in_reach(w, *actor, *seed, reach_p, &r)) {
        r.failure = "seed out of reach"; return r;
    }
    if (!w.terrain.empty() && w.terrain.contains(actor->pos) &&
        w.terrain.is_water(actor->pos)) {
        r.failure = "cannot sow on water"; return r;
    }
    const PropId energy_p = prop_id(w, "energy");
    const Value* ev = energy_p != kNoProp ? w.prop_of(*actor, energy_p) : nullptr;
    const std::int64_t e0 = ev ? ev->i : 0;
    add_cond(r, "energy", e0, kSowCost);
    if (energy_p == kNoProp || !ev || ev->i < kSowCost) {
        r.failure = "actor lacks energy to sow"; return r;
    }
    set_change(r, actor->id, energy_p, e0, e0 - kSowCost);
    // the propagule is spent — integrity 0 reaps it through the normal path
    const PropId integ = prop_id(w, "integrity");
    if (integ != kNoProp) {
        const std::int64_t si = w.prop_int(*seed, integ, 100);
        set_change(r, seed->id, integ, si, 0);
    }
    // the crop: species props, bare of fruit, marked cultivated at growth 0
    SpawnSpec s;
    s.pos = actor->pos;
    if (const SpeciesDef* sp = w.species.find_name(tv->s)) {
        s.kind = sp->name;
        s.material = sp->material;
        s.props = sp->props;
    } else {
        s.kind = tv->s;
        const PropId p_sm = prop_id(w, "sprout_material");
        const Value* mv = p_sm != kNoProp ? w.prop_of(*seed, p_sm) : nullptr;
        if (mv && mv->type == ValType::Text)
            s.material = w.materials.id_of(mv->s);
    }
    const PropId p_fc = prop_id(w, "fruit_count");
    if (p_fc != kNoProp && s.props.get(p_fc))
        s.props.set(p_fc, Value::integer(0));
    const PropId p_cult = prop_id(w, "cultivated");
    if (p_cult != kNoProp) s.props.set(p_cult, Value::integer(1));
    const PropId p_g = prop_id(w, "growth");
    if (p_g != kNoProp) s.props.set(p_g, Value::integer(0));
    r.spawns.push_back(s);
    r.possible = true; r.ticks = 1;
    r.notes.push_back("sow '" + tv->s + "'");
    return r;
}

PredictionResult predict_irrigate(const World& w, const InteractionContext& ctx) {
    PredictionResult r; r.law = 7; r.law_name = "biology.cultivation";
    const Entity* actor = w.find(ctx.actor);
    const Entity* plant = w.find(ctx.targets.front());
    if (!actor || !actor->alive) { r.failure = "no living actor"; return r; }
    if (!plant || !plant->alive) { r.failure = "no living plant"; return r; }
    const PropId p_fc = prop_id(w, "fruit_count");
    if (p_fc == kNoProp || !w.prop_of(*plant, p_fc)) {
        r.failure = "target is not a fruiting plant"; return r;
    }
    const PropId reach_p = prop_id(w, "reach");
    if (!in_reach(w, *actor, *plant, reach_p, &r)) {
        r.failure = "plant out of reach"; return r;
    }
    // water must be near the PLANT — irrigation is geography, not a flag:
    // a dry field far from a channel cannot be watered by wishful thinking.
    // The scan radius is in terrain CELLS (kIrrigateWaterScan), converted
    // to world units by the grid pitch.
    if (w.terrain.empty()) { r.failure = "no terrain"; return r; }
    const std::int64_t cell = std::max(1, w.terrain.cell);
    const std::int64_t scan = kIrrigateWaterScan * cell;
    bool water = false;
    for (std::int64_t dy = -scan; dy <= scan && !water; dy += cell)
        for (std::int64_t dx = -scan; dx <= scan; dx += cell) {
            const Vec2 q{plant->pos.x + static_cast<std::int32_t>(dx),
                         plant->pos.y + static_cast<std::int32_t>(dy)};
            if (w.terrain.contains(q) && w.terrain.is_water(q)) { water = true; break; }
        }
    if (!water) { r.failure = "no water within irrigation reach"; return r; }
    const PropId energy_p = prop_id(w, "energy");
    const Value* ev = energy_p != kNoProp ? w.prop_of(*actor, energy_p) : nullptr;
    const std::int64_t e0 = ev ? ev->i : 0;
    add_cond(r, "energy", e0, kIrrigateCost);
    if (energy_p == kNoProp || !ev || ev->i < kIrrigateCost) {
        r.failure = "actor lacks energy to irrigate"; return r;
    }
    set_change(r, actor->id, energy_p, e0, e0 - kIrrigateCost);
    const PropId p_ic = prop_id(w, "irrigation_credit");
    if (p_ic != kNoProp) {
        const std::int64_t ic0 = w.prop_int(*plant, p_ic, 0);
        set_change(r, plant->id, p_ic, ic0,
                   std::min<std::int64_t>(100000, ic0 + kIrrigateCredit));
    }
    r.possible = true; r.ticks = 1;
    r.notes.push_back("irrigate +" + std::to_string(kIrrigateCredit) + " ticks");
    return r;
}

}  // namespace

PredictionResult BiologyModel::predict(const World& w,
                                       const InteractionContext& ctx) const {
    if (ctx.parameters.action == "sow") return predict_sow(w, ctx);
    if (ctx.parameters.action == "irrigate") return predict_irrigate(w, ctx);
    PredictionResult r;
    r.law = id(); r.law_name = name();
    const Entity* actor = w.find(ctx.actor);
    const Entity* partner = w.find(ctx.targets.front());
    if (!actor || !actor->alive) { r.failure = "no living actor"; return r; }
    if (!partner || !partner->alive || partner->id == actor->id) {
        r.failure = "no living partner"; return r;
    }
    const PropId contained = prop_id(w, "contained");
    if (contained != kNoProp && prop_bool(w, *actor, contained)) {
        r.failure = "actor is contained"; return r;
    }
    if (contained != kNoProp && prop_bool(w, *partner, contained)) {
        r.failure = "partner is contained"; return r;
    }

    // ---- heredity compatibility -------------------------------------------
    // Natural mating still requires the SAME locus schema — divergent
    // schemas are different species. Within a schema, the diploid distance
    // tiers (Genetics.hpp) decide fertility: allele drift past
    // kGenDistSterile is reproductive isolation, the hybrid band [400,750)
    // yields sterile F1s. Locus gain/loss children carry a NEW schema and
    // speciated at spawn (maybe_speciate).
    if (actor->genome.loci.empty() || partner->genome.loci.empty()) {
        r.failure = "no genome"; return r;
    }
    if (actor->kind_name != partner->kind_name ||
        !compatible_genomes(*actor, *partner)) {
        r.failure = "incompatible genomes"; return r;
    }

    // ---- maturity -----------------------------------------------------------
    const PropId age_p = prop_id(w, "age");
    const PropId adult_p = prop_id(w, "adult_age");
    for (const Entity* p : {actor, partner}) {
        const std::int64_t adult_age = adult_p != kNoProp
            ? w.prop_int(*p, adult_p, kDefaultAdultAge) : kDefaultAdultAge;
        const std::int64_t age = age_p != kNoProp ? w.prop_int(*p, age_p, 0) : 0;
        add_cond(r, "age", age, adult_age);
        if (age < adult_age) {
            r.failure = "not mature (age " + std::to_string(age) +
                        " < " + std::to_string(adult_age) + ")";
            return r;
        }
    }

    // ---- fertility ----------------------------------------------------------
    const PropId fert_p = prop_id(w, "fertility");
    for (const Entity* p : {actor, partner}) {
        const std::int64_t f = fert_p != kNoProp ? w.prop_int(*p, fert_p, 0) : 0;
        add_cond(r, "fertility", f, kFertilityMin);
        if (f <= 0) { r.failure = "sterile"; return r; }
    }

    // ---- reach ---------------------------------------------------------------
    const PropId reach_p = prop_id(w, "reach");
    if (!in_reach(w, *actor, *partner, reach_p, &r)) {
        r.failure = "partner out of reach"; return r;
    }

    // ---- reproduction cooldown (Phase 9): World-Truth timer on the actor ----
    // `last_reproduce` records the clock tick of the last successful birth;
    // `repro_cooldown` (entity/species prop, default kDefaultReproCooldown)
    // gates the next. Without this, Driver's controller-side cooldown was
    // the only brake and population grew exponentially -> OOM.
    const PropId last_rep_p = prop_id(w, "last_reproduce");
    const PropId cool_p = prop_id(w, "repro_cooldown");
    const Value* last_rep_val = nullptr;
    std::int64_t cooldown = kDefaultReproCooldown;
    if (cool_p != kNoProp) cooldown = w.prop_int(*actor, cool_p, cooldown);
    if (cooldown > 0 && last_rep_p != kNoProp) {
        last_rep_val = w.prop_of(*actor, last_rep_p);
        const std::int64_t last = last_rep_val ? last_rep_val->i
            : -static_cast<std::int64_t>(cooldown);
        const std::int64_t elapsed =
            static_cast<std::int64_t>(w.clock_.tick()) - last;
        add_cond(r, "repro_cooldown", elapsed, cooldown);
        if (elapsed < cooldown) {
            r.failure = "reproduction cooldown (" +
                        std::to_string(elapsed) + "/" +
                        std::to_string(cooldown) + " ticks)";
            return r;
        }
    }

    // ---- parental budget: BOTH parents pay for the offspring ------------------
    // Maternal investment is a species trait: `birth_energy` (milliJ,
    // default kChildInitEnergy) is the newborn's reserve. Conservation is
    // EXACT — the litter's energy is split across the parents: each pays
    // neonatal/2 and the child receives the whole amount (2*share). A
    // parent with too little energy, or hunger above kParentHungerMax,
    // cannot reproduce — scarcity stops births through the same laws as
    // everything else, never through a population cap.
    const PropId be_p = prop_id(w, "birth_energy");
    // floor keeps a degenerate low allele from making births free — the
    // cheapest possible litter still costs each parent real reserves.
    const std::int64_t neonatal =
        be_p != kNoProp ? std::clamp<std::int64_t>(
            w.prop_int(*actor, be_p, kChildInitEnergy), 20000, 400000)
                        : kChildInitEnergy;
    const std::int64_t share = neonatal / 2;   // milliJ per parent
    const std::int64_t litter = share * 2;     // exact conserved total
    const PropId energy_p = prop_id(w, "energy");
    const PropId hunger_p = prop_id(w, "hunger");
    const PropId thirst_p = prop_id(w, "thirst");
    std::int64_t parent_energy[2] = {0, 0};
    {
        int pi = 0;
        for (const Entity* p : {actor, partner}) {
            const Value* ev = energy_p != kNoProp
                ? w.prop_of(*p, energy_p) : nullptr;
            const std::int64_t have = ev ? ev->i : 0;
            parent_energy[pi++] = have;
            add_cond(r, "parent_energy", have, share);
            if (hunger_p != kNoProp) {
                const std::int64_t h = w.prop_int(*p, hunger_p, 0);
                Condition hc;
                hc.what = "parent_hunger"; hc.actual = h;
                hc.required = kParentHungerMax; hc.met = h <= kParentHungerMax;
                r.conditions.push_back(std::move(hc));
                if (h > kParentHungerMax) {
                    r.failure = "parent too hungry to reproduce (hunger " +
                                std::to_string(h) + " > " +
                                std::to_string(kParentHungerMax) + ")";
                    return r;
                }
            }
            if (energy_p == kNoProp || !ev || ev->i < share) {
                r.failure = "parent lacks energy reserve for offspring";
                return r;
            }
        }
    }

    // ---- offspring genome: recombine + mutate ---------------------------------
    const std::uint64_t tick = w.clock_.tick();
    // stamp the cooldown + charge gestation hunger on the actor — both are
    // causal StateChanges, so ledger replay and state_hash see them.
    if (last_rep_p != kNoProp) {
        StateChange ch;
        ch.entity = actor->id; ch.prop = last_rep_p;
        ch.had_before = last_rep_val != nullptr;
        ch.before = last_rep_val ? *last_rep_val : Value::integer(0);
        ch.after = Value::integer(static_cast<std::int64_t>(tick));
        r.changes.push_back(ch);
    }
    // Parental payments — symmetric: BOTH parents lose `share` energy
    // (together exactly the litter's `litter` milliJ) and gain gestation
    // need-costs (hunger + thirst — carrying young dehydrates the
    // mother). Recorded as causal StateChanges so the ledger shows
    // exactly where the child's reserve came from.
    {
        int pi = 0;
        for (const Entity* p : {actor, partner}) {
            if (energy_p != kNoProp)
                set_change(r, p->id, energy_p, parent_energy[pi],
                           parent_energy[pi] - share);
            if (hunger_p != kNoProp) {
                const Value* hv = w.prop_of(*p, hunger_p);
                if (hv && hv->type == ValType::Integer) {
                    const std::int64_t nh =
                        std::min<std::int64_t>(1000, hv->i + kParentHungerCost);
                    if (nh != hv->i)
                        set_change(r, p->id, hunger_p, hv->i, nh);
                }
            }
            if (thirst_p != kNoProp) {
                const Value* tv = w.prop_of(*p, thirst_p);
                if (tv && tv->type == ValType::Integer) {
                    const std::int64_t nt =
                        std::min<std::int64_t>(1000, tv->i + kParentThirstCost);
                    if (nt != tv->i)
                        set_change(r, p->id, thirst_p, tv->i, nt);
                }
            }
            ++pi;
        }
    }
    const std::int64_t mut = [&] {
        const PropId mp = prop_id(w, "mutation_rate");
        return mp != kNoProp ? w.prop_int(*actor, mp, kDefaultMutationRate)
                             : kDefaultMutationRate;
    }();
    // ---- offspring genotype: diploid Mendelian recombination ---------------
    // breed_child() segregates one allele per locus from EACH parent
    // (deterministic hash, no RNG state), mutates, expresses the phenotype,
    // and reports distance/inbreeding/sterility/vigor. Legacy haploid
    // entities enter as homozygous diploid views.
    ChildGenetics cg = breed_child(w, *actor, *partner, tick, mut, 0);
    Genome child = cg.genome;

    // Reproductive isolation tiers: beyond kGenDistSterile the pairing
    // fails outright — divergent lineages cannot interbreed naturally.
    if (cg.distance >= kGenDistSterile) {
        r.failure = "genetically incompatible (distance " +
                    std::to_string(cg.distance) + ")";
        return r;
    }

    // Structural mutation — locus gain/loss (speciation). Rare: derived from
    // the actor's mutation_rate (permille / 20). A gained locus is drawn from
    // the species' declared gene pool (data/species.txt `gene` lines) that the
    // child does not already carry; a lost locus is any existing one (never
    // the last). Because compatibility now runs on DISTANCE, a lineage that
    // gains or loses a locus drifts toward reproductive isolation — species
    // emerge from divergence, never from a table.
    std::string struct_note;
    const std::int64_t struct_p = mut / 20;
    if (struct_p > 0 && !cg.diploid.loci.empty()) {
        const std::uint64_t sh = heredity_hash(w.world_seed, actor->id,
                                               partner->id, tick,
                                               cg.diploid.loci.size(), 7);
        if (sh % 1000 < static_cast<std::uint64_t>(struct_p)) {
            const std::uint64_t sh2 = heredity_hash(w.world_seed, actor->id,
                                                    partner->id, tick,
                                                    cg.diploid.loci.size(), 8);
            if ((sh2 & 1) && cg.diploid.loci.size() > 1) {
                const std::size_t idx =
                    static_cast<std::size_t>(sh2 % cg.diploid.loci.size());
                const PropId lost = cg.diploid.loci[idx].prop;
                cg.diploid.loci.erase(cg.diploid.loci.begin() +
                                      static_cast<std::ptrdiff_t>(idx));
                child.loci.erase(std::remove_if(child.loci.begin(),
                                                child.loci.end(),
                                                [&](const auto& pr) {
                                                    return pr.first == lost;
                                                }),
                                 child.loci.end());
                const PropertyDef* ld = w.props.find(lost);
                struct_note = "locus loss: " + (ld ? ld->name : "?");
            } else {
                const SpeciesDef* sp = w.species.find_name(actor->kind_name);
                if (sp) {
                    std::vector<PropId> pool;
                    for (const PropId g : sp->genes)
                        if (!cg.diploid.get(g)) pool.push_back(g);
                    if (!pool.empty()) {
                        const PropId np = pool[sh2 % pool.size()];
                        const PropertyDef* pd = w.props.find(np);
                        std::int64_t allele = 0;
                        if (pd && pd->has_range)
                            allele = pd->lo + static_cast<std::int64_t>(
                                heredity_hash(w.world_seed, actor->id,
                                              partner->id, tick, np, 9) %
                                static_cast<std::uint64_t>(pd->hi - pd->lo + 1));
                        else
                            allele = w.prop_int(*actor, np, 0);
                        cg.diploid.set(np, allele, allele, diploid_dom(np));
                        if (pd && pd->has_range)
                            allele = std::clamp<std::int64_t>(allele, pd->lo, pd->hi);
                        child.set(np, allele);
                        struct_note = "locus gain: " +
                                      (pd ? pd->name : "?");
                    }
                }
            }
        }
    }

    // ---- offspring phenotype: expressed props ---------------------------------
    // Identity expression for numeric traits: allele -> prop value (clamped
    // to the declared range). Needs start at zero so the child metabolizes
    // like every other organism — immortality by omission is not allowed.
    SpawnSpec s;
    s.kind = actor->kind_name;
    s.material = actor->material;
    s.pos = {(actor->pos.x + partner->pos.x) / 2,
             (actor->pos.y + partner->pos.y) / 2};
    s.genome = child;
    s.diploid = cg.diploid;
    // Emergent speciation: spawn-commit registers a derived SpeciesDef when
    // the child's locus set matches no existing schema.
    s.allow_speciation = true;
    // Developmental baseline: the newborn expresses its species template —
    // every NON-gene prop (circulation, thermoregulation, vocal tract,
    // tradecraft, max_energy...) exactly like a genesis founder does.
    // Gene loci then overwrite with inherited alleles below. Without this
    // merge, births were phenotypically incomplete: missing blood_volume,
    // consciousness, communicate_range, vocal_capability, hardness and
    // every other non-heritable species trait.
    if (const SpeciesDef* sp = w.species.find_name(actor->kind_name))
        for (const auto& [spid, sval] : sp->props.entries)
            s.props.set(spid, sval);
    // ---- CL-1 brain inheritance (Baldwin, Phase 2) ---------------------------
    // Only SLOW weights + hyper-genes cross the generational boundary; the
    // newborn's h/replay/fast state starts empty (installed at spawn-commit).
    // Reproductive isolation: hidden-size mismatch OR mean weight distance
    // beyond kMaxBrainGeneticDistance -> the pairing is refused, which is
    // how divergent lineages become separate species without a species table.
    if (w.brains_) {
        const BrainGenome ga = brain_genome_of(w, *w.brains_, actor->id);
        const BrainGenome gb = brain_genome_of(w, *w.brains_, partner->id);
        if (ga.valid || gb.valid) {
            if (!ga.valid || !gb.valid ||
                brain_genetic_distance(ga, gb) > kMaxBrainGeneticDistance) {
                r.failure =
                    "brain genomes incompatible (reproductive isolation)";
                return r;
            }
            s.brain = brain_child_genome(w, actor->id, partner->id, ga, gb);
        }
    }
    // Epigenetic transmission (Nhịp 3): a parent's EXTREME consolidated
    // trauma — |charge| >= inherit_charge AND stability >= inherit_stability
    // — becomes a vague born-mark in the child, at most 2 marks total.
    // No disease is inherited by name; only the scar itself, keyed by the
    // material/kind that caused it. Peace fades it; renewal consolidates it.
    {
        const MindParams ip = mind_params(w, *actor);
        auto transmit = [&](EntityId who) {
            const AgentMind* mp = w.find_mind(who);
            if (!mp) return;
            auto scan = [&](MaterialId mat, const std::string& kind,
                            const MemoryEngram& g) {
                if (s.legacy.size() >= 2) return;
                if (g.emotional_charge <= -ip.inherit_charge &&
                    g.stability >= ip.inherit_stability)
                    s.legacy.push_back({mat, kind, g.emotional_charge});
            };
            for (const auto& [eid, snap] : mp->memory)
                scan(snap.material, snap.kind_name, snap.engram);
            for (const BornEngram& bm : mp->born_memories)
                scan(bm.material, bm.kind_name, bm.engram);
        };
        transmit(actor->id);
        transmit(partner->id);
    }
    const PropId hunger2 = prop_id(w, "hunger"), thirst2 = prop_id(w, "thirst"),
               fatigue2 = prop_id(w, "fatigue");
    for (const auto& [pid, allele] : child.loci) {
        const PropertyDef* pd = w.props.find(pid);
        if (!pd || (pd->type != ValType::Integer && pd->type != ValType::Fixed))
            continue;
        std::int64_t v = allele;
        if (pd->has_range) v = std::clamp<std::int64_t>(v, pd->lo, pd->hi);
        s.props.set(pid, Value::integer(v));
    }
    if (hunger2 != kNoProp) s.props.set(hunger2, Value::integer(0));
    if (thirst2 != kNoProp) s.props.set(thirst2, Value::integer(0));
    if (fatigue2 != kNoProp) s.props.set(fatigue2, Value::integer(0));
    // conditioning: the newborn starts at its own genetic `endurance_base`
    // allele — trained `endurance` is NOT copied (Baldwin runs through
    // selection on the loci, not through prop inheritance). The species
    // template merge above may have supplied a flat `endurance`, so the
    // allele always wins here — same as before the baseline merge.
    {
        const PropId p_en = prop_id(w, "endurance"),
                   p_eb = prop_id(w, "endurance_base");
        if (p_en != kNoProp && p_eb != kNoProp) {
            const Value* bv = s.props.get(p_eb);
            const std::int64_t base = bv ? bv->i : 0;
            s.props.set(p_en, Value::integer(
                std::clamp<std::int64_t>(base, 0, 1000)));
        }
    }
    // The newborn's energy reserve is carved out of what BOTH parents
    // paid — without this prop the child was unbounded (missing energy
    // used to mean "free actions forever").
    if (energy_p != kNoProp)
        s.props.set(energy_p, Value::integer(litter));
    // ---- diploid outcome markers ---------------------------------------------
    // Hybrid-zone offspring (mule-like) are born sterile; outcrossed
    // compatible pairs get the heterosis flag; every child records its
    // genetic distance and inbreeding coefficient for the inspector.
    {
        const PropId gd_p = prop_id(w, "genetic_distance");
        if (gd_p != kNoProp)
            s.props.set(gd_p, Value::integer(cg.distance));
        const PropId f_p = prop_id(w, "inbreeding_f");
        if (f_p != kNoProp)
            s.props.set(f_p, Value::integer(cg.inbreeding));
        if (cg.sterile && fert_p != kNoProp)
            s.props.set(fert_p, Value::integer(0));
        if (cg.vigor) {
            const PropId hv_p = prop_id(w, "hybrid_vigor");
            if (hv_p != kNoProp) s.props.set(hv_p, Value::boolean(true));
            // bounded vitality bonus: +10% energy ceiling (integer permille)
            const PropId me_p = prop_id(w, "max_energy");
            if (me_p != kNoProp) {
                const PropertyDef* mpd = w.props.find(me_p);
                const std::int64_t cur = mpd && mpd->has_range
                    ? std::clamp<std::int64_t>(
                          s.props.get(me_p) ? s.props.get(me_p)->i : mpd->lo,
                          mpd->lo, mpd->hi)
                    : (s.props.get(me_p) ? s.props.get(me_p)->i : 500000);
                const std::int64_t nv = cur + cur / 10;
                s.props.set(me_p, Value::integer(
                    mpd && mpd->has_range ? std::min(nv, mpd->hi) : nv));
            }
        }
        // Inbreeding depression: F >= 250 permille (0.25) scales fertility
        // down proportionally (up to -60%) — hidden deleterious load
        // expresses through reduced fecundity, the classic signature.
        if (!cg.sterile && cg.inbreeding >= 250 && fert_p != kNoProp) {
            const Value* fv = s.props.get(fert_p);
            const std::int64_t f0 = fv ? fv->i : 0;
            const std::int64_t dep =
                std::min<std::int64_t>(600, cg.inbreeding * 2);
            s.props.set(fert_p, Value::integer(
                f0 * (1000 - dep) / 1000));
        }
    }
    // Phase 10.4 passive immunity: the mother passes up to 2 of her
    // strongest cleared-antigen signatures to the newborn as temporary
    // immune memory — not heritable alleles, a borrowed shield that fades
    // with `passive_immune` ticks.
    {
        const PropId ic_p = prop_id(w, "immune_count");
        int n = ic_p != kNoProp ? static_cast<int>(w.prop_int(*actor, ic_p, 0))
                               : 0;
        n = std::min(n, 8);
        const int give = std::min(n, 2);
        if (give > 0) {
            for (int i = 0; i < give; ++i) {
                const PropId sp = prop_id(w, ("immune_sig" +
                                              std::to_string(i)).c_str());
                if (sp == kNoProp) continue;
                s.props.set(sp, Value::integer(
                    w.prop_int(*actor, sp, 0)));
            }
            const PropId cc = prop_id(w, "immune_count");
            if (cc != kNoProp) s.props.set(cc, Value::integer(give));
            const PropId psc = prop_id(w, "passive_sig_count");
            if (psc != kNoProp) s.props.set(psc, Value::integer(give));
            const PropId pp = prop_id(w, "passive_immune");
            if (pp != kNoProp)
                s.props.set(pp, Value::integer(2000));
        }
    }
    s.rel_from.push_back({"parent_of", actor->id});
    s.rel_from.push_back({"parent_of", partner->id});
    r.spawns.push_back(s);
    // Phase 11.3: monotonic per-actor reproduction counter — the epoch salt
    // for heritable-trait mutation rolls, mirroring drift_rolls.
    {
        const PropId rmr = prop_id(w, "repro_mutation_rolls");
        if (rmr != kNoProp) {
            const std::int64_t rv = w.prop_int(*actor, rmr, 0);
            set_change(r, actor->id, rmr, rv, rv + 1);
        }
    }

    r.possible = true;
    r.ticks = ctx.parameters.ticks > 0 ? ctx.parameters.ticks : 4;
    r.notes.push_back("offspring genome: " +
                      std::to_string(child.loci.size()) + " loci, mutation_rate=" +
                      std::to_string(mut) +
                      " dist=" + std::to_string(cg.distance) +
                      " F=" + std::to_string(cg.inbreeding) +
                      (cg.sterile ? " sterile-hybrid" : "") +
                      (cg.vigor ? " vigor" : "") +
                      (struct_note.empty() ? "" : "; " + struct_note));
    return r;
}

std::unique_ptr<INaturalLawModel> BiologyModel::clone() const {
    return std::make_unique<BiologyModel>();
}

}  // namespace simlab
