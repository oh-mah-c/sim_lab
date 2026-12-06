// Headless CL-1 evaluation harness: run a Primordial Genesis world under
// brain_control and report survival/emergence metrics. No SDL, no LLM.
//
//   genesis_bench [seed] [grid] [tribes] [per_tribe] [cycles] [planet] [parallel]
//
// Deterministic: same args -> same state_hash. Prints a report every
// --report cycles plus a final ledger action histogram.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "simlab/World.hpp"
#include "simlab/Genesis.hpp"
#include "simlab/Driver.hpp"
#include "simlab/Species.hpp"

using namespace simlab;

static std::int64_t prop_of(const World& w, EntityId id, const char* name,
                            std::int64_t dflt = 0) {
    const Entity* e = w.find(id);
    if (!e) return dflt;
    const PropertyDef* d = w.props.find_name(name);
    if (!d) return dflt;
    return w.prop_int(*e, d->id, dflt);
}

int main(int argc, char** argv) {
    PrimordialParams pp;
    pp.seed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 7;
    pp.grid = argc > 2 ? std::atoi(argv[2]) : 48;
    pp.tribes = argc > 3 ? std::atoi(argv[3]) : 2;
    pp.per_tribe = argc > 4 ? std::atoi(argv[4]) : 4;
    const std::int64_t cycles = argc > 5 ? std::atoll(argv[5]) : 300;
    pp.planet = argc > 6 ? std::atoi(argv[6]) != 0 : false;
    const bool parallel = argc > 7 ? std::atoi(argv[7]) != 0 : true;
    const std::int64_t report =
        std::getenv("GB_REPORT") ? std::atoll(std::getenv("GB_REPORT")) : 100;

    World w(pp.seed, "data");
    const PrimordialWorld pw = build_primordial(w, pp);

    DriverState st;
    st.curiosity = true;
    st.concurrent = true;
    st.brain_control = true;
    st.parallel_think = parallel;

    auto sapient_stats = [&](std::size_t& alive, std::size_t& total,
                             double& energy, double& hunger,
                             double& thirst) {
        alive = total = 0; energy = hunger = thirst = 0;
        for (EntityId id : w.entities_of_kind(KindName("sapient"))) {
            const Entity* e = w.find(id);
            if (!e || !e->alive) continue;
            ++alive;
            energy += prop_of(w, id, "energy", -1);
            hunger += prop_of(w, id, "hunger", -1);
            thirst += prop_of(w, id, "thirst", -1);
        }
        total = pw.founders.size();
        if (alive) { energy /= alive; hunger /= alive; thirst /= alive; }
    };

    std::size_t fa = 0, ft = 0;
    double fe = 0, fh = 0, fth = 0;
    sapient_stats(fa, ft, fe, fh, fth);
    std::printf("genesis_bench seed=%llu grid=%d tribes=%d per=%d planet=%d "
                "parallel=%d cycles=%lld founders=%zu\n",
                (unsigned long long)pp.seed, pp.grid, pp.tribes,
                pp.per_tribe, (int)pp.planet, (int)parallel,
                (long long)cycles, pw.founders.size());
    std::printf("t=%6llu alive=%2zu/%2zu energy=%.0f hunger=%.0f thirst=%.0f\n",
                (unsigned long long)w.clock_.tick(), fa, ft, fe, fh, fth);

    std::map<std::string, std::pair<std::uint64_t, std::uint64_t>> acts; // ok,fail
    EventId cursor = 1;
    for (std::int64_t c = 0; c < cycles; ++c) {
        autonomous_run(w, 1, &st);
        // fold ledger events since cursor
        for (const CausalEvent& ev : w.ledger.history()) {
            if (ev.id < cursor) continue;
            if (ev.action == "metabolize" || ev.action == "ecology") continue;
            auto& a = acts[ev.action];
            if (ev.failed) ++a.second; else ++a.first;
        }
        cursor = w.ledger.next_id();
        if ((c + 1) % report == 0 || c + 1 == cycles) {
            sapient_stats(fa, ft, fe, fh, fth);
            std::printf("t=%6llu alive=%2zu/%2zu energy=%.0f hunger=%.0f "
                        "thirst=%.0f hash=%016llx\n",
                        (unsigned long long)w.clock_.tick(), fa, ft, fe, fh,
                        fth, (unsigned long long)w.state_hash());
        }
    }

    // final action histogram
    std::vector<std::pair<std::string, std::pair<std::uint64_t, std::uint64_t>>> v(
        acts.begin(), acts.end());
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) {
        return a.second.first + a.second.second >
               b.second.first + b.second.second;
    });
    std::printf("--- actions (ok/fail) ---\n");
    for (const auto& [name, cf] : v)
        std::printf("  %-14s %6llu / %6llu\n", name.c_str(),
                    (unsigned long long)cf.first,
                    (unsigned long long)cf.second);
    sapient_stats(fa, ft, fe, fh, fth);
    std::printf("FINAL alive=%zu/%zu hash=%016llx\n", fa, ft,
                (unsigned long long)w.state_hash());
    return 0;
}
