# sim_lab — Sunnyworld Open-ended Evolution Engine

Pure C++20 world-simulation engine per `TODO.md`. No SDL, no rendering,
no floats in simulation state — deterministic fixed-point only.

## Layout

- `include/simlab/` — public headers (Types, Rng, Clock, Properties,
  Materials, Deposits, Entity, Relations, Spatial, Terrain, Causal, Laws,
  World, WorldGen)
- `src/` — implementations
- `data/` — declarative content: `properties.txt`, `materials.txt`,
  `deposits.txt`, `processes.txt`, `species.txt`, `influx.txt`
  (last four optional)
- `tests/test_main.cpp` — verification suite

## Commands

    make            # build build/tests
    make test       # run the suite
    make clean

Data files are loaded from `data/` relative to the working directory
(`World(seed, "data")`). Adding a material = editing `data/materials.txt`;
no engine code changes.

## Invariants (do not break)

- Determinism: seeded per-stream RNG (`World::rng(name)`), sorted
  containers for iteration, `state_hash()` must match across replays.
- World Truth vs belief: law models read entity/material properties only;
  agent knowledge (future layers) must never write into `Ontology`/entities.
- Causality: every state change goes through `World::interact` ->
  `EventLedger`; nothing mutates entity props outside `interact`.
- `integrity` reaching 0 destroys an entity (convention used by physics).
- Deposits are World Truth (`Entity::deposit` + `DepositRegistry`), never
  agent knowledge. `deposits.txt` is optional; `create_deposit()` seeds
  `deposit_remaining` (from `reserve`) and `exposed` (= surface accessibility).
- `RelationshipGraph` edges are open string types in a sorted set —
  deterministic iteration; included in `state_hash()`.
- Ecology (seed bank + edge influx): `World::ecology_tick` runs once per
  `advance_ticks` and commits ONE "ecology" causal event. `death_drops`
  ("material=count,..." text prop on a corpse) spawns its manifest once
  (`death_drops_done` marker); drops whose MATERIAL defines `sprout_rate`
  are propagules — they get `sprout_target`/`sprout_material`/`sprout_since`
  and germinate when `sprout_rate` x elapsed ticks >= 1000 permille-ticks
  AND local terrain moisture/temperature fit the `sprout_*` band (static
  terrain -> batch-exact, no per-tick credit). `data/influx.txt` declares
  `influx_zone`s: stateless hash schedule
  (`stream_seed(seed, zone, tick) % interval == 0`), `capacity` gate,
  migrant templates with `prop`/`gene`/`innate` (innate verbs -> AgentMind).
- Memory (Ebbinghaus, "Nhịp 1"): `AgentMind::MemorySnapshot` and
  `DiscoveryRecord` carry a `MemoryEngram` (clarity/stability/
  emotional_charge/rehearsal_count/decay_accum/last_rehearsal). There is NO
  FIFO cap — `World::decay_minds(n)` runs once per `advance_ticks` and
  forgets via the integer-exact `accum += n*rate; drop = accum/stability`
  recurrence (batch-exact for any dt -> LOD-safe, replay-safe). Salience
  encoding in `perceive()`/`learn_from_event()`/`witness_from_event()`:
  |charge| >= `mind_imprint_threshold` forges a deep memory in one exposure
  (`imprint_base_stability + |charge|*amygdala_multiplier`); rest events
  run `sleep_consolidate` (top-|charge| stability doubling + prune below
  `mind_sleep_prune_threshold`). Retrieval blurs via `recalled_pos` /
  `recalled_prop` (deterministic hash on entity+seed+clarity) — stored
  truth is never mutated. `mind_*` props (data/properties.txt,
  domain=cognitive) tune each mind; `gene mind_*` loci make traits
  heritable. Save format v13.
- Neuro-emotional dynamics (Nhịp 2-3): `AgentMind::neuro` (NeuroState)
  holds the four heritable axes (threat/reward/pattern/empathy coupling,
  tuned once from `mind_*` props) plus transient panic/rage/grief. NO
  disease flags exist — every "disorder" is an axis phase-shift:
  `allostatic_shift` bends axes permanently on shocks <= -mind_trauma_charge
  (genome decides WHICH axis bends); `maybe_spurious_association` writes
  false aversive engrams when pattern_coupling>1600 & panic>500;
  `reward_gain` scales positive plan scores in plan_multi (anhedonia);
  `panic_relief` + `compulsion_bonus` reward actions that calmed panic;
  Driver's executive override (panic/rage/grief > threshold) skips
  plan_multi for reflex strike/flee/rest; flashback in perceive()
  re-vividifies deep negative engrams matching material/kind. Epigenetic
  marks: reproduce() transmits up to 2 born_memories (clarity 250,
  stability 1500, charge*30%) for parent engrams with |charge|>=900 &
  stability>=9000. Charge sign convention: trauma NEGATIVE, satisfaction
  POSITIVE. Save format v14.
- Cognitive aptitudes (Nhịp 4): four heritable axes in MindParams —
  plan_horizon (1..6, feeds generate_hypotheses -> plan_multi depth AND
  beam=4+2*h), abstraction_gain (>1200 generalizes fresh imprints to
  visible same-material/kind entities via upsert_memory_g, scaled
  (gain-1000)/1000; also scales Discovery evidence_for), motor_precision
  (scales impact/extraction force, composite product integrity, tool-wear
  collateral, and skill stability gains in run_experiment),
  theory_of_mind (>1000 infers conspecific agitation from OBSERVED MOTION
  between perceive() sightings only — witness events don't count — as a
  `mood:<id>` Belief; scales communicate claim-count/authority/trust).
  Brain cost: drift_needs drains `energy` by
  mind_brain_metabolic_cost * ((horizon-2) + (abstraction-1000)/1000)
  permille-granular, remainder in `mind_brain_accum` (Euclid LOD-exact).
  Need drift scales: `juvenile_need_scale` (permille, species prop + gene
  locus) discounts hunger AND thirst while `age < adult_age`;
  `thirst_scale` (permille, species prop + gene locus, default 1000)
  discounts thirst at ALL ages and composes with the juvenile discount.
  Both accumulate fractional credit in `need_accum_hunger`/
  `need_accum_thirst` so per-tick and batched drift stay bit-identical.
  NOTE: state_hash covers the causal ledger, so batch-vs-stepped
  advance_ticks legitimately differ in metabolize EVENT COUNT — LOD
  invariance applies to prop math, not ledger granularity.
- Worldgen: `WorldGenerator::generate(world, params)` fills `world.terrain`
  (elevation/moisture/temperature/water/vegetation/slope, integer units —
  see Terrain.hpp) then places deposits only where `deposits.txt`
  `condition` clauses hold, plus species (data/species.txt) entities. Fully deterministic via
  coordinate hashing — no floats, no RNG state. `WorldGenerator::validate`
  checks consistency (e.g. no surface deposit on water).

## Cognition layers (Nhịp 1–4.5)

- `MemoryEngram` (clarity/stability/emotional_charge/rehearsal/decay_accum)
  replaces FIFO memory; Ebbinghaus decay in `World::decay_minds` is
  Euclidean-batched (dt-invariant). Salience: trauma negative, satisfaction
  positive. Semantic drift jitters low-clarity recalls.
- Neuro axes (`mind_threat/reward/pattern/empathy_gain`) tuned once from
  props; panic/rage/grief decay Euclid; allostatic shift + epigenetic
  `born_memories` on reproduce; flashbacks & spurious associations emerge
  from charge x gain — no disease flags anywhere.
- Aptitudes (`mind_plan_horizon/abstraction_gain/motor_precision/
  theory_of_mind`) are heritable genes scaling plan depth, discovery,
  craft precision, and social inference; `mind_brain_metabolic_cost`
  drains energy in `drift_needs` (integer remainder prop keeps dt-invariant).
- Pair-bonding (4.5): positive engrams from reproduce/share scaled by
  `mind_pair_bond_gain x empathy`; `bond_bonus` in plan scoring rewards
  share->bonded and strike->negative-engrams. Bereavement flips dear
  engrams (charge>=700) negative + grief/rage. Jealousy: witnessing a
  bonded partner reproduce/share with a rival floods rage and marks the
  rival. `mind_parental_drive` writes deep imprints (stability 9500)
  parent<->child at birth; drive 0 writes nothing.
- NOTE: `state_hash` includes the causal ledger, so batched vs per-tick
  `advance_ticks` differ in metabolize event COUNT (valid); drain math
  itself is dt-invariant.
- Care depth (4.5b): `bonded_distress()` infers a bonded entity's welfare
  from ToM mood belief + imprint depth + OBSERVABLE snapshot signs
  (quantity==0, integrity<400) — private needs of others are never read.
  `detect_problems` emits `ProblemKind::BondedDistress`; `gen_candidates`
  adds bonded engrams as targets plus `move` candidates aimed at the
  remembered position; `care_bonus` in plan_multi scores share/move-
  toward on satisfaction scale, gated by own hunger/thirst pressure vs
  empathy_coupling (starving low-empathy yields to self, extreme empathy
  yields to the bonded). `score_plan_hypothesis` maps care plan.score to
  Ps for this problem kind.
- Primitive social psych (Nhịp 5): `mind_conformity_gain/xenophobia_bias/
  ego_defense_gain` heritable. Conformity: `recent_witnessed` ring (v15)
  feeds `conformity_bonus` in plan_multi (>=3 familiar/collective
  conspecifics on same verb; discounted by abstraction). Ostracism:
  isolation_bias>1000 + no recent sighting or >=2 hostile engrams ->
  fused net-rate panic/grief drive in decay_minds (LOD-exact: drive and
  decay share one clamped expression). Reciprocity: crisis gift or
  witnessed defense of own enemy -> gratitude engram (stab 8500).
  Xenophobia: first-sight conspecific stranger gets wary negative mark
  (xenophobia*30/100); collective mates get negative charge discounted.
  Ego defense: grief/rage>=700 + ego>1200 -> scapegoat stranger
  (pattern>1500 & empathy<800) or sublimate into sublimation_relief
  craft bonus (abstraction>1500, grief/rage *2/3).
- Save v15 adds recent_witnessed, sublimation_relief, ostracism_accum.
## Phase 10 — anatomy, trauma, circulation

- Species body plans live in `data/species.txt` as `body_part <name>
  <material> <slot> <role> <vital> <size>` lines inside a `species`
  block (`SpeciesDef::anatomy`). `World::build_anatomy` spawns them as
  contained `part_of` children (integrity 1000); called from worldgen and
  the interact spawn-commit (reproduce).
- Anatomy parts are identified by the `part_role` text prop — ordinary
  composite structure parts (spear head/shaft) do NOT have it, so
  `PhysicsModel` routes blows into anatomy only when role-marked parts
  exist; composites keep plain integrity damage.
- Severed parts KEEP their `part_of` edge (anatomical record) with
  `severed=1` + `contained=false`; `anatomy_function(body, role)` counts
  them against function. Amputating an arm removes the body's `wielding`
  edges (the tool drops).
- Circulation runs in `World::anatomy_drift` (inside `metabolize` and
  `flush_needs`): attached-part `bleed_rate` sum drains `blood_volume`
  via `blood_accum` Euclid remainder; clotting uses per-part
  `bleed_accum`; regen (+12/tick) needs energy>0 && thirst<800;
  `consciousness` mirrors `blood_volume`; bv<=0 -> integrity 0 + reap.
  Blood pools spawn as `blood`-material entities at 500-tick boundaries.
- `consciousness < 300` blocks ALL actions in `World::interact` (one
  gate) plus per-law `conscious_enough`/`anatomy_motor` (LawUtil.hpp)
  scale motor precision by arm function and blood volume.
- `sight_radius_of` (Cognition.cpp) scales by eye function and blood
  volume; LocomotionLaws scales speed by leg function.
- Pain: PhysicsModel adds `pain_level` changes on the body; delta pain
  in `learn_from_event` pumps `neuro.panic`/`neuro.rage` (split by
  threat_gain) and writes a negative trauma engram on the attacker.

## Phase 12.5 — myth, oral literature, ritual, diplomacy

- Mythogenesis runs in `World::myth_drift` (per-mind `myth_accum`, period
  100, each fire evaluated at its own historical tick, so dt=1xN == dt=N).
  A discovery that was tried but never Verified, whose engram has
  |emotional_charge| >= `mind_trauma_charge` (either sign), grows a
  `sacred:<key>` belief by `(agency_attribution_bias-300)/2 *
  abstraction_gain/1000` per period (agency < 400 = materialist, no myth).
  The first crossing of 600 spawns ONE `semantic_concept` per key with
  `sacred_key`, seed-derived `sacred_agent`, derived `appeasement_action`
  and `sacred_valence` ("curse" for trauma < 0, "blessing" for salvation
  > 0). No deity, rite or treaty names exist in code.
- Oral attrition shares the same period: a `lex:` belief not rehearsed for
  5000 ticks loses 10 per period; if its ENTRY has `oral_genre` set it
  loses only 1. Speaking (`communicate`) and chanting (`perform_ritual`)
  refresh `last_tick` in `myth_from_event`.
- `communicate` bumps `transmission_count` on up to 8 confident entries;
  at >= 150 transmissions with `oral_cadence_of` >= 500 the entry gets
  `poetic_cadence` + `oral_genre` ("proverb" with <= 3 siblings, else
  "epic"). Classic entries teach 3x (social_from_event) and lift the
  reciter's `social_legitimacy` by 15. `export_lexicon_codex` prints
  `EPIC`/`PROVERB` rows with raw_phonemes, cadence, transmissions, myth
  degree and chronicle_english.
- `consecrate` carves the sacred key (+ CausalClause via `compose_clause`)
  on a surface. An enclosure containing such an INSCRIPTION is inferred as
  `sanctuary` by `arch_function` (abstract concepts don't count).
- `perform_ritual` needs a sacred conviction or a mandate; offerings drain,
  legitimacy gain = clamp(80 + offered marginal value/50, 80, 300); a fire
  rite heats entities within 200 units and sterilizes by the Phase 11 rule.
  Grievance relief = 60 + sanctuary pull/5 for same-tongue minds in range.
- Diplomacy ledger: `diplo_table` text on `language` entities, codec in
  Cognition.cpp (`diplo_parse/render/bump/mark_trade`):
  `peer:trust[:ft][:host];`. Trust is always stored numerically; `host`
  follows trust <= -600; `ft` is set ONLY by a free_trade treaty and lapses
  below trust 0. Gifts move real goods and add clamp(value/20, 50, 400);
  cross-border `steal` subtracts 150; hostile pairs refuse `trade`, and
  every mind of both tongues gets `hostile_tongue:<peer>` = 1000.
  `treaty` needs trust >= 500 and a bilingual envoy (>= 600); clause is
  free_trade at trust >= 700, else non_aggression, carved as a Rosetta
  inscription (`language_id2` + `clause_atoms` from the envoy's words).
- Save format v18 adds `myth_accum`.

## Performance conventions (optimization pass, state_hash-neutral)

- Builds: `make` (build/, -O2), `make MODE=release` (build-release/,
  -O3 -flto), `make MODE=profile` (build-profile/, -pg for gprof). The
  engine is integer-only, so every mode yields the same `state_hash`.
- Property ids by name: NEVER call `props.find_name("x")` on a hot path.
  Use `SIMLAB_PID(w.props, "x")` (per-call-site cache keyed on
  `PropertyRegistry::uid()`), or for functions resolving many names per
  call `static thread_local SeqPidCache c; SeqPid pid(c, w.props);` then
  `pid("x")`. Both REQUIRE string literals (pointer-keyed caches; temporary
  strings must go through a static literal table, see kImmuneSigNames).
  `PropertyRegistry::uid()` changes on every mutation/copy, invalidating
  caches automatically.
- Content registries (`props/materials/deposits/processes/species/influx`)
  are `SharedReg<R>` copy-on-write handles: clones share one registry; a
  write through `add/parse/load_file/mut()` detaches first.
- `Entity::kind_name` is a `KindName` (interned `const std::string*`,
  process-wide append-only pool). Compare literals with
  `e.kind_name == SIMLAB_KIND("enclosure")` (pointer compare).
  `World::entities_of_kind(k)` lists ids of a kind in creation order
  (dead included) — use it instead of scanning `entities` for one kind.
- `World::speculative` (set by `plan_multi` on its clones): advance_ticks
  only runs `flush_needs(minds)`, `dissipate_heat`, `decay_minds`; no
  per-entity metabolize pass, ecology/language/political/myth/terrain
  drift, witness learning or `*_from_event` hooks. Never true on a real world.
- Spatial queries beat full-entity scans: `spatial.for_each_within(pos,r,fn)`
  (Spatial.hpp) visits the same dist2<=r^2 set as scanning `entities` with
  no allocation/sort — use it for order-free reductions (max/any) inside
  per-entity drift passes (anatomy_drift does this for contamination,
  antipyretic and mutagenic neighbourhood reads).
- Observable-prop snapshots: `w.observable_props()` is sorted by PropId;
  collect effective props by walking `e->props.entries` + the material's
  `props` map once (instance wins, exactly like `prop_of`) instead of
  calling `prop_of` per observable prop — see `perceive`/`snapshot_now`.
- `SIMLAB_SIM_BENCH=N ./build/sunnyworld_viewer --selftest 1` runs N pure
  sim cycles headless and prints avg/p50/p95 ms + state_hash — the fast
  way to A/B engine performance without SDL.
- `DriverState::parallel_think` pre-computes `brain_decide` for all agents
  on a thread pool against the frozen round-start world (thread-count
  invariant, NOT sequential-equivalent — engages only above ~48 minds).
- `World::lod_stride_` (default 1, transient — never saved/hashed): the
  viewer's Time Warp sets it to 4 and back to 1 when warp ends
  (`SIMLAB_SIM_STRIDE=N` emulates it in simbench). At stride>1 metabolize
  treats ONLY minds as active (every other entity joins the dormant
  catch-up path with per-entity phase stagger `id % stride`), and
  `perceive()` skips the memory/engrams block for entities unmoved since
  their last write while still emitting the Observation. Deliberately
  changes state_hash during warp (epidemiology/birth timing shift);
  stride 1 is bit-identical.
- The capstone test prints `capstone fingerprint: ... state_hash=...`;
  baseline hashes for SIMLAB_CYCLES 100/300/500/800 are d43a7c624c9084ec /
  fe23ce3faf80853c / 1270c51471227658 / d978b3ec11b5982d (re-baselined
  for Phase 19: quantum_observe writes math:/phenomenon:/qlaw: beliefs
  into agent minds and Driver's quantum_step/hunt-force read them, so
  the ledger diverges; content_hash is unchanged at ecdfe1d6288bf455 /
  acb20ad3a9575888 / 31e4d11aebf23ed6 /
  6f62e05292f578fb — only event ordering/counts moved). A pure
  optimization must reproduce them exactly.
- Locomotion stride is balance-critical: `move` actions use
  `ctx.parameters.ticks = 1` (~8 world units/step at speed 6000-8000).
  Raising the stride to even 2x collapses the capstone civilization
  (agents disperse to remote food clusters before reaching
  `adult_age`, then starve: dead≈39, zero lineages). `PredictionResult.
  ticks` is pinned to 1 inside `LocomotionModel::predict` so stride and
  world-time stay decoupled — do NOT raise it without redesigning the
  survival/metabolism balance and re-verifying emergence.

## Phase 12.6 — warfare, logistics & emergent weapons R&D

- `WarfareModel` (law 23, src/WarfareLaws.cpp): `launch` (target, ammo
  [, launcher]), `coat` (source), `don`/`doff` (armor), `mobilize` (foe;
  note `depot:<enclosure>`). Peace is `diplomatic_parley` note
  `peace:<enclosure|0>:<material|->:<qty>` (SocialLaws).
- Material channels (data only): `edge_sharpness` (cut/bleed),
  `blunt_mass` (impulse through soft armor), `elasticity` + `tensile`
  (launchers), `armor_penetration_resist` (worn via `wearing` relation:
  sharp x (1000-apr)/1000, blunt x (1000-apr/3)/1000), `volatility` +
  `expansion_force` (blast), `coat_toxin`/`coat_strain` (penetrating
  edge -> blood `toxin_load` / ActiveInfection). Composites take the MAX of
  parts; `launch_impulse` EMERGES from elastic frame x tensile part x
  (1000 + frame_mass/10)/1000 x motor — heavy frames are siege engines.
- `lawutil::deliver_blow(w,r,target,E,Blow,striker,wear)` is the single
  body/structure damage path (PhysicsModel impact, launch, blast). Wounds
  note `victim=<id> mech=<bleed|blunt|projectile|blast|toxin|thermal>`.
- `lawutil::blast`: impulse = expansion x (500+casing/2)/1000 x
  (1000+mass/50)/1000, radius 50+expansion/4, linear falloff; bodies take a
  blunt "blast" blow, enclosures lose integrity. ThermalModel fires it when
  a charge (volatility>=300, expansion>=300) crosses 4000-3*volatility.
- Structures: launch/blast damage = E x (500+blunt)/(5000 x (500+barrier));
  below integrity 300 the wall is BREACHED (access_barrier -> 0). `take`/
  `steal` of goods inside a barred (>=500) enclosure fails from outside its
  footprint unless the actor owns it.
- Morale: `World::morale_drift` inside metabolize/flush_needs, per tick
  (soldiers = war_target>0 are physiology_coupled -> LOD-exact). Target =
  500 +150 leader (defer_to within communicate_range) +150 supply (stocked
  depot reached directly or on terrain wear>=100) -500 hunger>=700 / -200
  >=500 - pain/3 +100 known epic; step 5/tick; <200 sets `routed`=1,
  >=400 clears it.
- `war_from_event` (Cognition): arms race (`weapon_counter:<mech>`,
  `armor_tech_bias` beliefs on victim and same-tongue kin within 600),
  `war:<tongue>` beliefs from war_target changes, peace ownership transfer
  (`owns:<enc>`). `arms_race_bonus` feeds plan_multi scoring.
- Defeat (peace precondition): >= 2/3 of the tongue's soldiers marching on
  the other routed or dead, or their depot breached.

## Phase 13 - observation gate (renderer)

- Render CORE is SDL-free and linked into the tests: `src/render/*.cpp`,
  `include/simlab/render/` - `ProceduralAtlas` (every sprite generated from
  data/*.txt at load: material tiles/icons from physical props, species
  standees from `body_part` anatomy or inferred from reach/vocal props,
  fruit dots exactly proportional to fruit_count/max_fruit, 47-shape wall
  autotiling with integrity cracks, weapon icons from edge/blunt/elastic/
  coat channels, per-language procedural glyph scripts) and
  `capture(const World&, ViewRect, FogOfWar&) -> RenderSnapshot` (viewport
  culled, back-to-front). `FogOfWar` (viewer state, not World Truth):
  Unexplored / Shrouded (architecture remembered, motion hidden) / Visible;
  Tribe vision (minds of one language_id) or God Eye.
- `build/sunnyworld_viewer` (`make viewer`, src/render/sdl/viewer_main.cpp):
  SDL3 (vendored third_party/SDL-main, static, X11 dlopen'ed; compile-time
  X11 headers in third_party/x11-headers) + Dear ImGui 1.92.9
  (third_party/imgui). Software renderer only (GL never loaded). The sim
  runs on a worker thread under a mutex; the UI thread only snapshots/reads.
  Ground pre-composited into one target texture; world drawn at 1/2 res and
  upscaled nearest; ImGui layer cached, re-rasterized on input or every 4th
  frame. `--selftest N` (SDL_VIDEO_DRIVER=dummy) checks render-only frames
  leave state_hash unchanged and prints frame ms / RSS. Diagnostics:
  SIMLAB_VDEBUG=1 (per-pass ms), SIMLAB_VSKIP bitmask.
- `EventLedger::set_byte_budget(bytes)`: optional RAM bound on the retained
  ledger window (0 = off, the default; the viewer uses 16 MB). Eviction is
  the same deterministic fold into archived_hash.

## Phase 14 — Primordial Genesis & Patron gameplay layer

- `simlab/Genesis.hpp` `build_primordial(World&, PrimordialParams)`: naked
  tick-0 world (worldgen with `skip_species={founder}`), drinkable shoreline
  `water` stock entities, founders with ONLY the species `innate` verbs
  (data/species.txt `innate <verb>`), personality genes
  (`mind_abstraction/threat/reward/empathy_gain`), energy = max_energy,
  `last_reproduce = 0`. Sets `World::ruleset |= kRulePrimordial`.
  `primordial_violations()` counts pre-made culture (must be 0 at tick 0).
- `World::ruleset` (save v19, hashed ONLY when non-zero → legacy hashes
  unchanged). `kRulePrimordial`: an awake animal (consciousness >= 300, no
  stock) resists being eaten whole; a living species individual is not a
  wieldable tool.
- Planet mode is encoded in the WORLDGEN seed
  (`WorldGenerator::planet_seed/planet_dims/planet_latitude`, bit 63): climate
  belts by latitude, ocean rim, ridged ranges, several continents. Legacy
  seeds (bit 63 clear) keep the original analytic fields.
- `DriverState` flags (all default OFF → every pre-existing scenario is
  bit-identical): `curiosity` (babble_step: idle minds try unknown verbs on
  remembered non-animal THINGS in reach; `omen:<verb>[:<mat>]` beliefs are
  heeded by personality and fade when ignored; `beacon:x:y` / `site:x:y:r`
  beliefs walk scouts/builders, builders try `enclose` with remembered loose
  solids; round-robin discover budget; wield reflex needs the verb),
  `concurrent` (World::defer_time: one round's actions share the clock, the
  world advances once by the longest action), `possessed` (driver skips the
  player's avatar — it only perceives).
- Viewer-side `simlab/render/Patron.hpp` (SDL-free, linked into tests):
  `PatronJournal` (Rosetta lexicon per tongue: heard/carved words, player
  guess + tag, CONFIRMED only when the guess matches the word's concept gloss
  and it was witnessed; milestones = first completed verb by a sapient + first
  culture kind; Resonance; pins; notes) saved as `slotN.sav.journal`.
  `patron_scan(const World&, ...)` is incremental and read-only.
- `FogOfWar::Mode::Avatar` = only the possessed body's eyes.
- Viewer: player commands are queued and run on the UI thread while it holds
  the world lock (never blocks on a sim cycle). Demo screenshot:
  `SDL_VIDEO_DRIVER=dummy SIMLAB_VDEMO=80 SIMLAB_VTAB=1 sunnyworld_viewer --selftest 4 --shot f.bmp`.

## Phase 14b — planetary globe & seamless zoom (viewer)

- Planet scale 2:1: `PrimordialParams::planet_w/planet_h` (1024x512,
  2048x1024 default in the menu, 4096x2048). The planet is ANALYTIC (pure
  field functions of the planet-coded worldgen seed, continental mask at
  planetary scales, uniform deep sea at the date line -> seamless E-W wrap);
  only a home region (`grid` x `grid*2/3`, best lowland longitude on the warm
  belt) is materialized + simulated. `planet_w = 0` keeps the old square
  planet (grid x grid).
- `simlab/render/Globe.hpp` (SDL-free): `PlanetMap` (albedo <= 2048x1024
  sampled once), `PlanetTiles` (32x32-cell colour tiles, LRU 384),
  `GlobeRenderer` (per-pixel inverse-projection table rebuilt only on
  radius/tilt change; integer N.L day/night from the world clock, rim glow,
  fog texels), `project/unproject`.
- Viewer: M / wheel-out at min zoom / pinch -> globe; drag spins; wheel/pinch
  toward the cursor; double click dives; crossing the radius threshold lands
  in 2.5D at that lon/lat. Surface wraps east-west and clamps at the poles;
  far terrain = analytic tiles under the region ground (ground texture is
  transparent only on planets). Mini-globe replaces the minimap on planets.
  Smoke test: `SDL_VIDEO_DRIVER=dummy SIMLAB_VPLANET=2048 SIMLAB_VGLOBE=1
  sunnyworld_viewer --selftest 4 [--shot prefix]` (exit 0 = globe, dive,
  wrap, wheel-out and hash checks passed).
- Planet ground (14b+): one chunked renderer (`draw_ground_chunks`, 32x32
  cells, 1 px/unit, LRU 96, 3 builds/frame, flat tile placeholder) for BOTH
  the simulated region (terrain grid: wear, lenses) and the dormant planet
  (analytic fields) -> no seam; unexplored = one dark haze everywhere.
  Valley worlds keep the single pre-composited ground texture.
- Menus: Title (Continue = newest of autosave/slots, New Game, Load, Quit;
  disabled entries when no save) and in-game Pause (Resume, Save, Load, New,
  Save & Quit to Title). Closing the window autosaves (`autosave.sav`).
  No world is built until New/Continue/Load; a decorative planet turns
  behind the title. Tests: `SIMLAB_PREF=<dir>/` redirects saves;
  `SIMLAB_VTITLE=1 sunnyworld_viewer [--shot p]` smoke-tests the flow.
- HUD (viewer): one slim top bar (play/pause + 1x/5x/20x/100x, day/hour,
  tribe, Resonance, Journal, View, Menu). Map overlays (former lenses 1-6),
  vision mode, panels and perf stats live in the View popup; status text is
  a fading toast; the Inspector opens only on selection; powers / possessed
  verbs sit in a bottom-left action bar; minimap / mini-globe bottom-right.

## Phase 16 — maritime physics, drowning & emergent watercraft

- All of it is gated by `World::kRulePrimordial` (legacy worlds keep water
  as a hard edge). Helpers in `lawutil` (LocomotionLaws.cpp):
  `water_depth` (sea = sea_level - elevation >= 20, basin lake 40, river
  12), `wave_at` (depth*3 + |wind|/4, 0..1000), `craft_of` (relation
  `aboard`), `sinking_load` (own excess over neutral buoyancy + 1000 g +
  gear), `swim_stroke_cost`, `craft_capacity_left`.
- Locomotion: depth <= `kWadeDepth` (25) = wade; deeper needs
  `note == "swim"`: fatigue += stroke cost, `swim_skill` +1, fatigue at 1000
  in deep water = -250 integrity per stroke ("drowning"/"drowned" in the
  evidence). `swim_stroke_cost` = (15 + depth/10 + wave/50 +
  |water_temp - normal_body_temp|/20 capped 600) x load x /(500+skill) —
  carried gear (wielding/wearing) sinks you via `sinking_load`; only
  entities with `normal_body_temp` pay the temperature term. Immersion
  heat loss is depth-scaled in thermoregulation: wade keeps the flat
  +80 ambient pull, swimming (>25 deep, not aboard) adds up to +140 —
  cold seas genuinely kill over a long crossing. Aboard a craft: on land
  the craft is hauled; in water the craft
  and every passenger move together, swell above `wave_rating` batters it
  ((wave-rating)/4+1 integrity), 0 = capsized (all thrown in); stepping
  from water onto land disembarks. `board` / `disembark` verbs (law 9):
  board needs reach, water within 2x reach, and craft lift >= the
  newcomer's sinking load on top of those aboard.
- Assembly (CompositionLaws): `float_capacity` = sum mass x (water - d)/d
  over the parts (material `density`), `wave_rating` = (150 + 25 x min(6,
  parts) + 0.6 x best part `waterproofing`) x motor precision. Raft of
  dry_wood ~250 (calm water); sealed with cured_hide ~640 (open sea). No
  craft names in code.
- Driver (game mode): `shore_sense` marches the heading stroke by stroke
  to the far shore and compares the cost (x (1000 + peril)/1000 x threat
  gain) with fatigue headroom; swim only if it fits (panic overrides),
  else board a remembered floating craft, else stay ashore and grow
  `want_cross` + remember `far_shore:x:y`. Beacons blocked by water don't
  fade. `want_cross >= 300` biases curiosity to bind lighter-than-water
  things (up to 4 parts) and to `board` them, never to disassemble a
  floating thing; `sail_step` paddles to the far shore first.
- Cognition: `maritime_lesson` — drowning/capsizing in an event's
  evidence raises `peril:deep_water` for the actor and every witness.
- Test: `test_maritime_swimming_drowning_and_watercraft` (legacy edge,
  depth/swell, swim + skill, drowning + witness fear, shore sense, raft vs
  sealed hull, sailing + landing, swell damage, the full emergent
  shore -> raft -> crossing chain, determinism).

## Phase 17 — trophic web, seasonal ranges & apex predators

- Data schema (data/properties.txt, domain tags matter): `trophic_tier`
  (0 flora .. 5 deep apex, observable so minds can read it off snapshots),
  `prey_tier_max` (highest tier a hunter may take; 0 = none), `scent_radius`,
  `herd_cohesion`, `territorial_radius`, `activity_phase` (0 any, 1
  diurnal, 2 nocturnal, 3 crepuscular — tick % 24 IS the hour),
  `fire_fear` (panic above fire_fear/2 suppresses hunting),
  `migration_drive` (permille per-tick fire chance), `anchor_x/y`
  (territory home, pinned on first drift), `growing_mask` +
  `dormant_growth_permille` (flora seasonality). NO species names in code.
- Seasons: `eco_season` (672 ticks/season, 2688/year) inside World.cpp;
  flora regrowth in `drift_needs` is scaled by `eco_growth_permille`, a
  weighted sum over the exact season counts of the dormant window —
  batched advance stays tick-equivalent. `growing_mask` is a bitmask over
  the four seasons (spring|summer|autumn = 7).
- Range drift lives inside `World::ecology_tick` (one "ecology" causal
  event per advance, same contract as influx): per-entity stateless hash
  schedule `stream_seed(seed,"range_drift",id*tick) % 1000 < drive`,
  gated by `eco_phase_active`. Suitability = the species' OWN declared
  `condition` bands evaluated on terrain fields plus the seasonal
  temperature offset (`eco_season_temp`) — migrants climb food/moisture
  gradients, territorial animals walk back inside `territorial_radius`
  of their anchor, `herd_cohesion` pulls toward same-kind neighbours.
  Two candidate rings (24 and 96 units) cross cell-scale gradients;
  hysteresis (+30) prevents jitter. Moves update pos + spatial index +
  traffic wear and are ledgered via event participants/evidence — the
  commit gate also accepts participants-only events so pure moves are
  never unledgered. The early-return guard scans for range-capable
  entities so a world with no seed bank/influx still migrates.
- Hunting is a Driver reflex (`hunt_step`, before the consume reflex):
  eligibility is `prey_tier_max > 0` + hunger/thirst > 400 +
  `activity_phase` + fire_fear/panic below threshold; prey is chosen
  from AgentMind MEMORY snapshots only (observable `trophic_tier` must
  be >= 1 and <= prey_tier_max, inside `hunt_range`/`scent_radius`).
  In reach: `consume` on dead/unconscious, `strike` on awake resisters;
  beyond: `move` toward the remembered position. World Truth is never
  queried for the decision — only for action legality inside interact.
- New species (all data): `migrant_herd` (tier 1 grazer, migration_drive
  600, herd_cohesion 700), `pack_stalker` (tier 3, ptm 1, nocturnal),
  `ridge_apex` (tier 4, ptm 3, nocturnal, territorial 800),
  `shore_reaver` (tier 5 deep apex, ptm 4 — reaches sapients and weak
  watercraft crews near_water), `commensal_rat` (tier 1 pest, fertility
  900 — booms without predators, raid stored food via the generic
  forage/consume path, zoonosis via the existing spillover system).
- Cascades are emergent, not scripted: overhunting releases flora
  (consume x regrow), predator loss releases pests (fertility vs
  hunt_step), pest pressure on provisions + vectors activate Phase 11
  spillover. The "ecology" batch event stays skipped by NarrativeComposer
  (physics noise); the meaningful beats — strikes, kills, starvation,
  disease — already narrate through their own verbs.
- Viewer: 7th map lens "Ecosystem" (CellView.fauna/flora census is
  fog-filtered at capture; apex tier>=4 gets a red ring, migrants a
  chevron), atlas creature sprites shift hue/saturation/value by
  `trophic_tier` so predators read darker. Atlas/body plans remain fully
  data-driven — no per-species render code.
- Test: `test_trophic_ecology_seasons_and_apex` (schema parse, seasonal
  migration across a temperature/moisture gradient, growing_mask
  spring-vs-winter fruit, tier-gated hunt killing grazer while the
  mid-tier predator never touches a tier-3 sapient, apex reaching
  sapients, batched-vs-stepped determinism).

## Phase 18 — domestication, agriculture, metallurgy & specialization

- Domestication is a `share`-verb side path in `predict_share`
  (SocialLaws.cpp), gated purely on data: target needs `tameability > 0`
  and `wildness` above `bond_threshold`. Feeding consumes up to 20 units
  of the shared `quantity`, cuts the animal's `hunger`, and drops
  `wildness` by `tameability * eaten / 100`; at/below threshold a
  `bonded` relation edge is committed through `rel_changes`. Bonded
  animals take the normal storage path for `share` — `pack_load_bonus`
  widens the target `quantity` cap, which is how pack cargo loads.
  `wildness` is a `gene` locus on the domesticable species, so lowered
  wildness is heritable through the existing recombination system.
- Husbandry runs inside `World::ecology_tick` (one "ecology" ledger event
  per advance, LOD-batched): bonded animals accrue `milk_credit` /
  `wool_credit` (spawn `milk`/`wool` material entities at thresholds,
  reduced when the partner is hungry), and a bonded watchdog
  (`scent_alert_radius > 0`) smells higher-tier predators inside its
  radius on `alert_cooldown` and writes a `peril:` belief into the
  bonded partner's AgentMind — belief only, never World Truth.
- Bonded-follow lives in `range_drift`: a bonded animal with no range
  props still drifts, steering toward its bonded partner's position
  (hysteresis +30 like migration); range-capable bonded animals prefer
  the bond pull over territory when the partner is outside
  `territorial_radius`.
- Agriculture verbs in BiologyLaws.cpp: `sow` consumes a propagule-like
  target and spawns the species its material/kind declares, stamping
  `cultivated=1`, `growth=0`, declared `growth_ticks`; `irrigate`
  requires a real water cell within `kIrrigateWaterScan` TERRAIN CELLS
  of the plant (cell-scaled, not world units) and grants
  `irrigation_credit`. `drift_needs` accrues `growth` toward
  `growth_ticks` (clamped) and decays `irrigation_credit`; fruit regrow
  is gated to `growth >= growth_ticks` and treats
  `irrigation_credit > 0` as moisture 950 for that plant's env calc —
  all integer, all ledgered StateChanges, batch-exact.
- Granaries are emergent: `CompositionLaws` derives `granary_seal =
  ins_fac / 2` on spawned enclosures from insulation/coverage (no
  building names). `drift_needs` perishability slows `decay_rate` for
  contained items `part_of`-related to an enclosure carrying
  `granary_seal` — physical storage, not a storage verb.
- Metallurgy stays on the generic `process` law: new materials
  (`tin_ore`, `bronze`, `iron_ingot`, `wool`, `wool_cloth`, `grain`,
  `pulse`, `milk`) carry `smelt_temp`/`ore_tag`/`malleability`/
  `smelt_yield` descriptors; new processes (`smelt_bronze`,
  `smelt_iron`, `weave_wool`) are pure data. Output quantity scales
  with process efficiency, which rises with temperature margin over
  `min_temperature` — tests must heat well past the threshold for full
  yield.
- Specialization substrate: `learn_from_event` reinforces a
  `craft:<verb>` belief for craft-family actions, alongside the
  existing `yield:<action>:<material>` beliefs — surplus-driven craft
  focus emerges from reinforcement, no profession assignment anywhere.
- New species (all data): `trail_hound`, `dairy_beast`, `fiber_beast`,
  `draft_beast` (domesticable: tameability/wildness/bond_threshold +
  milk_yield/wool_yield/pack_load_bonus/mount_capable/scent_alert_radius
  as declared), `cultivated_grain`, `cultivated_pulse` (sowable crops:
  cultivated/growth/growth_ticks/irrigation_credit). No engine branch
  on any species or material name.
- Narrative: `sow`/`irrigate`/`share`/`process` template lines cover the
  new verbs; the ecology batch event remains intentionally un-narrated.
- Test: `test_domestication_agriculture_metallurgy` (62 checks) —
  feed-to-bond chain, bonded follow + milk/wool yields, watchdog
  alert belief, sow/growth/irrigation/fruit gating, granary seal vs
  open spoilage, bronze/iron/weave process quantities.

## Phase 19 — quantitative cognition, emergent mathematics & treatises

- Two-tier physics cognition in `Cognition.cpp` (`quantum_observe`,
  called from `learn_from_event` for every self-witnessed causal event):
  Tier 1 `phenomenon:<domain>` beliefs (buoyancy/smelt/trajectory)
  accumulate qualitatively from successful craft-family events — no
  math required. Tier 2 needs `mathneed:<tier>` (count/ratio/geometry)
  to cross 550 with `mind_abstraction_gain >= 1100`, which "spends" the
  need and forges a `math:<tier>` belief; sustained craft events then
  prove `qlaw:<domain>:p<param>` (status Verified) once phenomenon >=
  650, the matching math tier >= 550 and abstraction >= 1200.
- Parameters are MEASURED, never declared: buoyancy = (best remembered
  composite's live `float_capacity` minus actor `mass`) / 1000 clamped
  [1,950] — physical props aren't in memory snapshots, so the scholar
  reads the remembered entity's live props (the shore_sense precedent);
  trajectory = hardest `hardness` among remembered materials clamped
  [100,950]; smelt = fuel share permille of the richest known process
  recipe. Repeated proofs reinforce the standing `qlaw:*:p*` belief
  (+20 conf) instead of re-deriving.
- Event->domain map is verb-only, no content names: process/combine ->
  smelt+ratio, impact/strike -> trajectory+geometry, sow/plant/dig/
  irrigate -> geometry, share/consume -> count; any event touching an
  entity with `float_capacity > 0` adds buoyancy and upgrades a `count`
  need to `ratio` (loading a hull IS a ratio problem).
- Indigenous mathematics (`math_base_of`/`math_render`, Cognition.hpp):
  each `language_id` hashes (with world seed) to a base in {8,10,12,20}
  and a glyph style {tally,dot-bar,bar,script}; values render
  positionally with a base-marker letter and a 'o' zero — never an
  Arabic digit. Deterministic per (lang, seed).
- Treatises: `quantum_tables` appends `M|tier|conf`, `P|domain|conf`,
  `Q|domain|param|conf` lines to the `inscription` text payload at
  `engrave` (confidence >= 100 only). The `read` parser imports them at
  half confidence (cap 500) as Observed claims — a transmitted law is
  usable via `qlaw_param` (needs >= 300) but stays unproven until the
  reader re-earns it.
- Planner use (Driver.cpp only — laws never read beliefs):
  `quantum_step` (cooldown kQuantum=48) loads remembered in-reach
  composites to exactly `qlaw_param("buoyancy")` via
  `parameters.force`, gated on surplus (hunger/thirst <= 300);
  `predict_share` honors `parameters.force` as the requested transfer
  amount (capped by the normal rules); the hunt kill-blow scales
  `natural_force` by `qlaw_param("trajectory")/100` when proven.
- Rosetta: `export_lexicon_codex` emits a `MATH lang <id> base <b>
  style <s> sample8=… sample13=…` line per language so players can
  decode each tongue's numeral system.
- Test: `test_quantitative_cognition_and_notation` (32 checks) —
  notation determinism, share->phenomenon->mathneed->math->qlaw chain
  for buoyancy, trajectory-via-anvil-replacement and smelt-with-restocked
  furnace, parameters.force law+driver paths, M/P/Q carve + halved
  import, determinism hash.

## CL-1 Phase 0 — brain substrate (no behavior change)

- `include/simlab/Brain.hpp` + `src/Brain.cpp`: the integer-only neural
  substrate for the CL-1 blueprint (`ai_architecture_blueprint.html`).
  Nothing is wired into World/Driver yet — Phase 0 is arena + kernels +
  LUTs + hash RNG only, so `state_hash` is untouched.
- `BrainArena`: deterministic bump + per-size-class LIFO free-list over
  one slab carved into 64-byte cells; `alloc`/`free` return slab-relative
  offsets (data pointers are 64B-aligned via a computed base offset).
  Allocation order is a pure function of the call sequence.
- Kernels: `brain_dot_i8` (sequential int32 accumulation — the ONLY
  accumulation order, so results are SIMD-width independent),
  `brain_dense_i8` (`y = act(clamp_i8((dot >> shift) + bias))`).
  Weights int8 [-127,127], activations int8 [-128,127].
- Activations: 256-entry LUTs indexed by the raw int8 bit pattern,
  built lazily once in fixed-point (tanh via Padé u(27+u²)/(27+9u²) in
  Q20; sigmoid = tanh(u/2) composed by index arithmetic; linear =
  identity). Bit-identical on every platform/build.
- Hash RNG: `brain_rand_weight`/`brain_mutation_step`/
  `brain_mutate_blocks` derive every draw from (seed, salt/entity,
  index/tick, block) via `Rng::hash` — replay-identical, no wall-clock.
- Layout helpers: `brain_padded_cols` (rows padded to 16 cols, zero
  pad), `brain_dense_weight_bytes`/`brain_dense_bias_bytes`.
- Test `test_brain_phase0` (322 checks total incl. suite): LUT sanity,
  kernel determinism + hand-checked row, hash-RNG replay, arena
  alloc/free/alignment/live-bytes, sparse block mutation bounds,
  and a GMAC/s micro-benchmark. Measured ~1.2-1.5 GMAC/s scalar int8
  GEMV (64x96) on the dev box — replaces the blueprint's assumed 3.

## CL-1 Phase 1 — sensor, replay buffer & world model (shadow mode)

- `include/simlab/Sensor.hpp` + `src/Sensor.cpp`: the 96-channel int8
  encoder. Channels 0-15 intero (hunger/thirst/fatigue/energy/
  blood_volume/pain/consciousness/integrity/temperature/toxin/age...,
  per-channel scale+sign+offset tables), 16-23 NeuroState, 24-71 the
  6 nearest REMEMBERED entities x 8 features (dx/dy/dist normalized by
  sight_range, integrity, quantity-as-bulk, edibility, engram charge,
  clarity — all from `AgentMind::memory` snapshots, never World Truth),
  72-79 terrain under the agent, 80-95 last-action one-hot over the
  fixed 16-verb table (`sensor_verb_table`). `sensor_label` turns a
  committed CausalEvent into 25 channels: 16 intero deltas, 8 outcome
  classes (success/met/unmet/spawned/changes/parents/evidence), reward
  = homeostatic cost improvement.
- `Brain.hpp` Phase-1 structs: `BrainSlot` (h[64] int16 Q8 GRU state,
  last_action, BrainPending pre-commit snapshot, 16-transition replay
  ring), `BrainStore` (arena + `std::map<EntityId,BrainSlot>` + WM
  error/surprise observability sums), `BrainLayout`/`brain_layout()`
  (embed 96->64, minGRU z/h 64->64, manager 64->32->8, worker
  (64+8)->64->16+attn, WM 80->96->25, value 64->1 — all int8 weights,
  int16 biases in one arena block per brain).
- `brain_pre` (before the law loop in `World::interact`) encodes s_t,
  runs embed->minGRU->WM forward, stashes `BrainPending` (yhat, WM
  hidden, post-GRU h). `brain_post` (on BOTH the failed-event and the
  committed-event paths) builds the label, sigma = min(1000, L1/8),
  charge from neuro panic/rage/grief, stratified-replaces the
  min(charge+sigma) replay slot, then takes ONE integer SGD step on
  the WM output layer only (Huber-lite err, eta = 384 + sigma/2,
  dw clamp +-8, bias clamp +-4095). Manager/Worker/Value weights are
  allocated+hash-initialized but not yet forwarded (Phase 2 heads).
- Gating: `World::brain_shadow` (default false) + `DriverState.
  brain_shadow` propagated per cycle. Both hooks and `brain_gc`
  (called at the end of `decay_minds`) early-return on
  `w.speculative` — speculative clones share `brains_` via shared_ptr
  but must never allocate slots or write weights. With the flag off,
  `brains_` stays null and NOTHING runs: capstone state_hash is
  bit-identical (verified d978b3ec11b5982d @ 800).
- `brain_state_hash(store)`: FNV-1a over sorted slots — weights, h,
  replay, stats. NOTE: `BrainSlot::woff` is deliberately NOT hashed —
  it embeds the arena's heap-alignment slack (`slab_base_off_`), which
  is pointer-dependent; woff is allocator bookkeeping, not brain state.
- Snapshot observability: `RenderSnapshot` gains `brain_slots`,
  `brain_wm_mae`, `brain_avg_surprise` (-1 when shadow off).
- Test `test_brain_phase1` (143 checks): flag-off creates no store;
  flag-on state_hash == flag-off; two same-seed shadow worlds produce
  identical `brain_state_hash` (component-level diff diagnostics kept
  in the test); WM MAE windowed mean drops 7.55 -> 5.52 over 900
  rest/strike interacts; dead agents release arena slots via
  `advance_ticks` -> `decay_minds` -> `brain_gc`.

## CL-1 Phase 2 — heritable brains, CL-1 decision path, save v20

- `BrainGenome` (Brain.hpp): the Baldwin inheritance unit — `hidden`
  ({32,48,64,96} via `snap_hidden`), `lr_permille`, `trace_decay`,
  `mut_scale`, and the `slow` int8 weight block. Fast weights/h/replay
  are NEVER inherited: `brain_install_spawn` zeroes them at birth.
- Layout is now per-hidden-size: `brain_layout_h(H)` (cached per H);
  `brain_slot(w,store,id,genome?)` installs `genome->slow` verbatim when
  sizes match, else hash-inits and zeroes int16 biases. H=64 layout is
  byte-identical to Phase 1. `BrainArena` offsets are now cell-grid
  relative (`w8` adds `slab_base_off_`) so `reserve()` reallocs never
  invalidate handed-out offsets; `alloc` exhaustion auto-grows.
- `brain_decide(w,npc)` — the CL-1 controller: sensor_encode -> embed ->
  minGRU (on a COPY of h — decide never commits recurrent state) ->
  manager 32->8 drive logits + NeuroState personality bias -> worker
  (h8++drive)->64->16 verb logits + 16-dim attention query -> mask to
  `known_actions` (+move/rest) -> top-C=5 (verb,target) over the 6
  nearest remembered entities -> N=`mind_plan_horizon` WM imagination
  rollouts (discount `trace_decay`/1024) + terminal `Value` -> argmax
  with a `mut_scale`-scaled deterministic jitter. Returns
  `BrainChoice{verb,target,move_to}`.
- Inheritance: `reproduce()` (BiologyLaws.cpp) reads
  `brain_genome_of` for both parents when `w.brains_` exists; refuses
  the pairing (`r.failure="brain genomes incompatible (reproductive
  isolation)")` on hidden mismatch or
  `brain_genetic_distance > kMaxBrainGeneticDistance` (=180 permille of
  the int8 range, mean |dw|), else `SpawnSpec::brain =
  brain_child_genome` — hyper-gene pick + 64-weight block crossover
  (bit of `Rng::hash(seed,a,b,tick,block)`) + `brain_mutate_blocks` at
  the child's `mut_scale`, int16 biases re-clamped. Spawn-commit calls
  `brain_install_spawn`.
- `state_hash()` now mixes `brain_state_hash(*brains_)` whenever
  `brains_ && !speculative` — live brain weights/h/replay are World
  Truth from Phase 2 on. Worlds that never allocate a store hash
  exactly as before.
- Save format v20 serializes the whole BrainStore: arena
  capacity/high-water/live-bytes + per-size free lists, then per slot
  (sorted EntityId) hidden/hypers/woff/wbytes/weights/h/last_action/
  replay ring + WM stats. `BrainArena::restore_state` rebuilds
  bookkeeping; weights memcpy back at their offsets. v19 and older
  loads leave `brains_` null (lazy hash-init on next use).
- Driver: `DriverState::brain_control` (DEFAULT OFF) routes the
  cognition slot through `brain_step` -> `brain_decide` ->
  `InteractionContext` -> `interact()` before `discover_step`; the
  legacy plan_multi path remains the fallback when the brain cannot
  decide. `w.brain_shadow` is set when EITHER flag is on so the WM
  learn hooks still run under control. Default-off is deliberate:
  an untrained brain fires every cycle and starves the social reflexes
  (reproduce/communicate/engrave) — the capstone civilization collapses
  (alive 29 vs ~200, repro 6). plan_multi/clone_local are NOT yet
  removed; that is a Phase-3 decision once the WM has a training
  curriculum. `mind_brain_work` prop exists for the future MAC->energy
  metabolic charge (not yet wired).
- `data/properties.txt` gained `mind_brain_work`, `brain_hidden`,
  `brain_lr`, `brain_trace_decay`, `brain_mut_scale` — APPENDED LAST:
  PropId order feeds `Genome::loci` sorting and `inherit_allele`'s
  per-index draws, so mid-file insertion silently re-rolls all
  inheritance. `data/species.txt` deliberately has NO `gene brain_*`
  lines yet: loci count feeds `heredity_hash(...,loci.size(),...)`
  speciation draws, and +4 loci flipped an emergent-history assertion
  (beacon scout). Brain hyper-genes inherit through `BrainGenome`
  regardless; species-level drift can be added with a re-baseline.
- Test `test_brain_phase2` (69,737 checks incl. per-byte loops):
  decide determinism + h not committed, crossover validity/range/
  fast-state-empty/byte-exact install/double-call determinism,
  isolation on hidden-mismatch and saturated-weight divergence,
  state_hash sensitivity to a single weight perturbation, and a
  save->load->continue bit-identical `state_hash` +
  `brain_state_hash` round-trip.

## CL-1 Phase 3 — metabolism, plasticity, respiration, NarrativeHost

- Metabolic cost: `brain_decide` accumulates an estimated MAC count in
  `BrainSlot::mac_pending`/`mac_frac` (hashed into `brain_state_hash`,
  serialized). `drift_needs` (World.cpp) converts it to an `energy`
  StateChange via `mind_brain_metabolic_cost` permille and records
  `mind_brain_work` as a causal prop — big brains/deep rollouts eat.
- Respiration (PhysiologyLaws `anatomy_drift`, opt-in on `oxygen`
  prop): `organ_lung_gain`/`organ_gill_gain` read genome loci first
  then props; exchange `(gain*50/1000 - 4)` permille/tick runs OUTSIDE
  the organ gate so organ-less entities suffocate at -4/tick. Organ
  upkeep `(lung+gill)` drains via `resp_accum` Euclid remainder /50.
  `oxygen<350` decays `blood_volume`/`consciousness` and raises pain.
  Props appended at END of properties.txt (PropId-order invariant).
- Plasticity: `Transition` stores WM-hidden (`wh`); `BrainSlot::fast`
  (24,00 bytes) + `anchor` (birth-WM2 slow snapshot). `wm2_forward`
  merges slow+fast for inference; `brain_post` runs fast-weight SGD
  (eta_f = 1.5*eta, clamped +-96). `rest` verb triggers sleep
  consolidation: top-4 replay SGD + fast->slow transfer >>2 + L2-SP
  anchor pull >>4 (catastrophic-forgetting guard). All integer-only.
- Driver social floor: `brain_step` runs section-5 reproduce/
  communicate predicates FIRST inside the brain gate, then consults
  CL-1 only on `(now+npc)&7==0` cycles (sparse advisor ~1-in-8) and
  only when no urgent need (hunger/thirst>500 -> legacy path). The
  sparse design is the fix for the Phase-2 collapse: `brain_pre`/
  `brain_post` learn on EVERY interact regardless of chooser, so
  reflex-driven behavior still trains the WM.
- `brain_control` remains DEFAULT OFF. Curriculum parity achieved:
  `test_brain_curriculum` runs brain vs control worlds 600 cycles;
  alive>=1 in each and brain social-floor acts >= control-2.
- NarrativeHost (include/simlab/NarrativeHost.hpp + src/
  NarrativeHost.cpp): pimpl, `dlopen`s libllama from
  `third_party/llama-build/bin` (+ggml backends) — NO link-time dep;
  absent libs -> `active()==false`, safe-disable. Generation uses the
  modern `llama_batch_ext`/`llama_process` API (deprecated
  `llama_batch_get_one`/`llama_batch_free` caused free() corruption).
  Worker `std::jthread`, bounded deque; results keyed by EventId/
  EntityId for UI. NEVER touches state_hash — runs fully async.
  Makefile: -Ithird_party/lang-host includes + -ldl for tests.
- Tests: `test_amphibian_evolution` (7), `test_brain_curriculum`
  (determinism + control parity), `test_narrative_host` (7, real Qwen
  output + safe-disable path), plus a 2000-agent decide benchmark in
  curriculum (~12.5 ms/frame, under the 16.7 ms budget).
- Viewer wiring (Phase 3 completion): `sunnyworld_viewer` auto-starts
  the Qwen chronicler on real runs — `Viewer::start_llm()` spawns
  `llm_starter` (model load off the UI thread; ~Viewer joins it).
  Paths resolve CWD-first then relative to the exe (`/proc/self/exe`,
  `../` and `../../`); env overrides `SIMLAB_LLM_MODEL`,
  `SIMLAB_LLM_LIB`, `SIMLAB_NO_LLM=1` disables. Selftests/`--shot`
  paths skip it. `llm_scan` (in poll_world, frames%4==2) walks new
  ledger events and submits salience proxies for |charge|>=800 —
  death, successful reproduce, sapient spawn, or >=400 pain/integrity
  hit — with per actor+class cooldown (480/960 ticks) and <=4 submits
  per scan; `llm_drain` re-injects finished text as
  `NarrativeLine{llm=true}` (gold in Chronicle + callouts). The host
  is presentation-only: state_hash identical on/off.
  `DriverState.brain_control = true` is now the viewer default
  (ctor + reset_view) — CL-1 sparse-advisor + social floor drives
  sapients; `brain_shadow` hooks still train the WM on every interact.
- Continuous Chronicle (Biên Niên Sử, viewer-side): EVERY causal ledger
  event passing `llm_skip_verb` (i.e. all real actions — `rest`, `move`,
  `metabolize` etc. excluded) becomes a `ChapterFact` inside `llm_scan`
  (cap `kChronFactCap`=1024/window + `chron_overflow` counter). `chron_tick`
  flushes a chapter every ~300 ticks (>=2 facts), when the fact buffer
  fills, or immediately on a catastrophic trigger (first-seen entity
  kind, last sapient dying); `llm_ch_outstanding >= 8` applies
  backpressure. The LLM prompt carries only the first ~4800 chars of
  facts (plus an "…and N further events" note) — but the persisted
  record is COMPLETE: `record` (single-line `; `-joined) and `raw`
  (plain lines) hold every fact, written to `saves/chronicle_<world_seed>.md`
  as `### [t0 – t1] title` + body + `*(Dữ kiện gốc: ...)*` footer.
  Without a loaded model `chron_tick` still appends a raw "Records"
  chapter so the chronicle captures everything regardless. Facts are
  collected even while the host is inactive (the one-liner chronicler
  stays gated on `active()`). `NarrativeHost::submit_prompt(key, sys,
  user)` sends the chapter prompt — system prompt enforces
  truth-to-facts + title-line/prose format; user prompt carries
  `[Previous passage]` = `chron_tail` + world context + facts.
  `chron_load` reloads chapters + tail on world attach (from
  `planet_setup`, before the valley early-return). UI: the Field
  Journal "Chronicle" tab (J) is the SINGLE chronicle surface —
  `ui_chapters()` (click flies camera via `cam_goal` lerp, "Export .md"
  copies path) + the full live `cfeed` record with category filters +
  Firsts/milestones; the old floating Chronicle window and the codex
  "Chronicle" tab duplicate were removed (codex keeps "Codex chronicle"
  text lines only). Long bodies/facts are display-truncated at 6000
  chars (the .md keeps all). Config defaults: `max_new_tokens` 48->192,
  `n_ctx` 1024->2048. All presentation-only — state_hash untouched.

## CL-1 Phase 4 — 100% neural CL-1 + persistent GenePool

- `DriverState::legacy_planner_compat` (default false) splits `brain_step`
  in two: FALSE = 100% neural mode — `brain_decide` every cycle, undecidable
  -> `rest` (runs sleep consolidation), NO social floor, NO urgent-need
  gate, NO 1-in-8 sparsity, NO plan_multi fallback (natural selection is
  the only safety net). TRUE = the Phase-3 stabilized hybrid kept for the
  historical regression suite (social floor + urgent gate + sparse advisor).
  `brain_control` itself still defaults OFF for headless/tests; the viewer
  sets it true -> full neural mode in game.
- Allocation hygiene for 1-in-1 decide frequency: `brain_decide` and
  `Sensor::encode` use bounded stack top-k insertion arrays instead of
  heap vectors (state_hash-neutral).
- `GenePool` (include/simlab/GenePool.hpp + src/GenePool.cpp): hall of
  fame, top-32 `GenePoolEntry{BrainGenome brain, Genome body, kind,
  fitness, seen_tick}` sorted by fitness desc. `consider`/`bless`
  (bless = forced top, fitness = best+1) reject invalid brains and
  dedupe identical slow blocks. Binary save/load `saves/gene_pool.bin`
  (magic SPG1 v1, size-validated, body loci by prop name — forward
  compatible). `derive(world_seed, npc)` is a PURE function: 70% draw
  (hash % 10 < 7) -> block crossover of two hidden-matched donors +
  `brain_mutate_blocks` at child mut_scale + int16 bias clamp; else false
  -> caller falls back to hash-init. NEVER consumes RNG state, NEVER in
  state_hash — read-only world input like a beacon.
- `World::gene_pool` (const GenePool*, default nullptr) is read in
  `brain_slot` lazy init only: pool-derived genome wins over entity-locus
  hyper-genes. NOT copied by clone(), NOT in state_hash.
- Viewer wiring: `Viewer::gene_pool` member, `attach_gene_pool()` in
  new_world/load_slot (lazy-loads saves/gene_pool.bin once), periodic
  `save_gene_pool()` every 300 sim rounds + on slot save + autosave-on-
  quit. Fitness = age + 500/verified discovery + 10/memory entry.
- God-tools (inspector, has_mind block): "Bless" = `gene_pool.bless` the
  selected mind's BrainGenome + spawn 4 clones (full prop-bag copy, age
  reset to adult, `brain_mutate_blocks` step 4/350 permille, anatomy
  rebuilt). "Punish" = aversive shock: 3 freshest memory engrams ->
  charge<=-900/stability>=6000 + neuro panic/rage/grief spikes.
- Time Warp: topbar "Time" popup queues `warp` cycles; sim_loop runs them
  back-to-back in 40 ms slices with 1 ms gaps (UI stays responsive,
  ~25 rounds/s). Popup also has global `mutation_rate` override
  (permille slider, -1 = auto; applied to all genome-bearing organisms
  each harvest sweep) and shows pool occupancy.
- `test_gene_pool_evolution`: unit (ordering/bless/cap/derive
  determinism/~70% draw/save-load round-trip) + end-to-end (game1 empty
  pool -> harvest survivors -> game2 same seed inherits -> byte-exact
  slow-block install check + alive2 >= alive1).

## CL-1 Phase 4c — free will, 32 verbs, actor learning

- Reflex preemption is OFF when `legacy_planner_compat == false`
  (`neural_free` in Driver.cpp): wield/withdraw/forage/hunt/consume
  (incl. >900 desperation) and the executive panic/rage/grief override no
  longer hijack the agent. Affect reaches behaviour ONLY through rollout
  scoring in `brain_decide`: `homeo_q = 1024 - min(768, grief*3/4)` scales
  imagined reward r (anhedonia -> anorexia/withdrawal emerge), `panic_q`
  taxes predicted failure `yhat[16]`, `rage_q`/`panic_q` add/subtract on
  negatively-charged memory targets. NOTE: NeuroState panic/rage/grief
  are TRANSIENT (decay every tick) — tests must re-apply them per cycle.
- Verb space 16 -> 32 (`kActionVerbs`, `kActChannels`, `kSensorChannels`
  96->112): indices 0..15 FROZEN (p.a[4] sleep check + saved brains);
  16..31 = wield, unwield, withdraw, steal, take, trade, treat, chop,
  heat, evacuate, assemble, disassemble, carve, perform_ritual,
  consecrate, adjudicate. ("smelt"/"court" are not interact verbs.)
  `BrainLayout` grew accordingly: w2w is 32x64, wm1 input is H+32 —
  `brain_state_hash` and save v20 sizes follow `wbytes` dynamically.
- Actor learning (Phase 4c): `brain_forward` also runs the worker trunk
  (manager->drive->w1) into `BrainPending::w1hidden`; `brain_post` applies
  a REINFORCE-flavoured SGD step to the EXECUTED verb's w2w row
  (`adv = y[24]*8 + (sigma>=400 ? 96:0) - 64`, eta ~ lr/8, dw clamp +-4).
  Policy improves within a lifetime, not only across generations.
- `BrainArena` slab is now `alignas(64)` cells: the old uint64_t vector
  could REALIGN on growth, changing `slab_base_off_` and silently
  shifting every live brain's weights (nondeterminism — found via
  test_brain_curriculum diverging at cycle ~266). Offsets are now stable
  across realloc forever; do NOT revert to a plain vector.
- `test_brain_free_will`: 32-verb table/mask checks, panic+rage+grief
  agent with only move+rest never gets strike/flee, sustained-grief vs
  calm worlds produce different ledger action streams, w2w rows update
  only for executed verbs.

## CL-1 Deep cognition — social sensors, dream replay, synaptic forgetting

- Sensor layout re-carved (still 112 channels, dims unchanged): entity
  feats dropped `dist` 8->7 (`kEntityFeats`), entity block is now
  24..65; NEW social/temporal block 66..69 (`kChanKinship`,
  `kChanNeighborAffect`, `kChanInvSecurity`, `kChanScarcityPhase`);
  env moved 72..79 -> 70..77; spare 78..79; action one-hot still 80..111.
  `language_id` is domain=social so it is NOT in memory snapshots —
  kinship reads it LIVE via `w.prop_int` on the nearest remembered mind
  inside 2x sight radius, gated on both ids > 0; similarity =
  1000 - popcount(xor)*34 -> sensor_norm(sim*2-1000). neighbor_affect
  reuses the ToM `mood:<eid>` belief confidence (conf-500 scaled /4).
  inventory_security = min(1000, min(food_items,8)*140 +
  min(tool_integ,1000)/5)/1000 where food = remembered snapshots with
  observable `possessed_by == npc` AND material `nutrition` > 0, tool =
  own `wielding` relations' integrity. cycle_scarcity_phase = triangle
  wave over the 672-tick season (`tick%672`, apex mid-season).
- `Transition` gained `w1h` (64B worker hidden, written in brain_post
  from `BrainPending::w1hidden`) — dream replay re-drives the w2w row
  without re-running the trunk. Save format v21 serializes it.
- `rest` consolidation in brain_post now does THREE things on top of the
  old replay->wm2 SGD: (1) dream rollout — top-4 replay entries by
  charge*4+sigma re-run WM1->WM2 on stored `wh`/`y`, then a gentle w2w
  policy SGD on the dreamed verb (adv = y[24]*8 - 64 + sigma/charge
  terms, eta ~ lr/16, clamp +-3) so coping consolidates and charged
  failures are suppressed; (2) fast-weight decay `f -= f/16` before the
  fast->slow transfer (use-it-or-lose-it); (3) engram forgetting —
  memory engrams whose |emotional_charge| is below 200 and whose age
  since last_rehearsal exceeds the heritable `s.trace_decay` horizon
  get charge *= 3/4 and stability *= 3/8 — the cut MUST beat
  sleep_consolidate's x2 doubling (runs earlier in learn_from_event on
  the same rest) or stale traces never actually decay. Dreamed top-4
  engrams also get rehearse_engram + last_rehearsal = now.
- Stockpiling drive: the actor-learning advantage in brain_post adds
  `(sensor[kChanInvSecurity]*5)>>2` (bounded, ~8% of the reward swing)
  — a smooth gradient toward food/tool hoarding, never a rule; urgent
  hunger (y[24]) still dominates.
- `test_brain_deep_cognition` (19 checks): kinship +127 same language /
  negative foreign, neighbor_affect from the mood belief, lone-agent
  zeros, scarcity phase varies over the season, inventory_security from
  carried nutrition; dream rest shifts the w2w row vs a non-rest twin;
  forgetting attenuates weak engrams while a -900 trauma survives;
  fast weights decay toward zero.
- Verified: 90364 checks, 0 failures; capstone 335c58593ea91fb4
  unchanged (capstone runs without brain_shadow — CL-1 is inert there);
  dev==release AND seq==t1==t8 bit-identical on brain-active tests
  (curriculum hash 508a3f5371ff440c, parallel_think 310e9d9fe378f2aa
  in both dev and release builds).

## Open-ended invention (runtime material synthesis)

- Sensor layout is now 112 channels: entity feats 4 slots x 7 (24..51),
  a 16-channel material-attribute focus block (52..67: 8 attrs x
  focus-A/focus-B, order hardness/flammability/nutrition/toxicity/
  conductivity/density/temperature/edge_sharpness after scarcity),
  social 68..71, env 72..79, action one-hot 80..111.
- `World::synthesized_` (vector<SynthRecord>) + `SpawnSpec::has_synth`/
  `SynthSpec` (8 attrs) let laws PROPOSE new materials; World commits
  them via `materialize_synth` (idempotent on synth_id, names
  `syn_%016llx`, provenance "synthesized"). synth_id =
  hash(sorted parent material ids, verb, temp_band) so A+B == B+A.
- ResourceLaws: `SmeltModel` (id 24, before ThermalModel — claims `heat`
  only when a target is already >= its material `smelt_temp`) and
  `SynthesisModel` (id 25, LAST law — fallback for `combine` >=2 targets
  and `process` with no authored process note). synth_attrs/clamp_attrs/
  blend_attrs (mass-weighted + interaction terms)/refine_attrs/
  smelt_attrs live in ResourceLaws.cpp.
- HARD RULE: synthesis/smelting reagents must never be living organisms
  — both models skip `w.species.find_name(kind_name) || w.find_mind(id)`
  (same gate as Driver's target scan), and only the parent reagents are
  consumed (extra in-reach targets survive). Without this, `process`/
  `combine` on sapients/bushes set integrity=0 and collapsed the
  capstone civ (dead=137, genome_carriers=0).
- Brain: `BrainSlot::tried` (uint64 keys of verb|material combos) feeds
  an epistemic bonus in brain_decide gated by a safety factor
  (hunger/thirst/panic); `brain_post` pays a bounded novelty reward on
  high-surprise safe outcomes. Driver pushes a second target for
  `combine` so brains can actually fire it. Save format v22 (synth
  records) + v23 (brain tried set).
- Viewer: Qwen cataloger polls `World::synthesized_` (mat_scan /
  llm_mat_drain in viewer_main.cpp), prompts NAME=/DESC=, sanitizes and
  appends [DISCOVERY] blocks to saves/discovered_materials.txt; the
  Field Journal "Chronicle" tab lists the catalog. Presentation only —
  never touches World state.
- Verified: 90408 checks, 0 failures; test_open_ended_invention 43
  checks (sensor attrs, combine->syn material + idempotent rediscovery,
  smelt vs thermal fallthrough, save/load state_hash, tried-set marks).

## Emergent Material Physics & Co-Evolutionary Pressure

- Detonation (spec 1.1): `World::detonation_drift(n)` runs once per
  `advance_ticks` (after terrain_wear_decay). Candidate = alive entity
  whose MATERIAL has flammability>=600 && stability<300 (material-prop
  scale, permille). Primed by entity `temperature`>700 deciC, terrain
  `temp_at`>700, or `last_impact_tick` within 40 ticks (stamped by
  deliver_blow when dmg>15). Blast: Chebyshev radius
  `clamp((flamm-400)/100 + dens/1e6, 1, 6)`, impulse
  `E=(flamm*(1000-stab))>>11`, damage `E/(d+1)` + shrapnel
  `(edge_sharpness*dmg)>>10`, victim `temperature += dmg>>1` (chain
  fuel), terrain heat+soot per covered cell, charge consumed with
  alive=false (multi-tick drift cannot re-detonate). `energetic_mix`
  (flamm 900, stability 60) is the canonical charge; ordinary fuels
  default stability=1000 -> inert.
- Coating (spec 1.2): `SynthesisModel` combine branch — |toxicity|>60
  reagent + edge_sharpness>45 reagent -> signed `coat_toxin` int8
  (+-128) on the sharp entity, toxicant consumed, NO synthesis.
  `deliver_blow` anatomy path injects the charge into body `toxin_load`
  (clamped 0..1000) on sharp hits dmg>=50 and decrements the striker's
  coat by the dose actually delivered. `consume` treats toxicity<-40
  as an edible purifying draught: `toxin_relief += -tox*units*2`
  scrubs toxin_load instead of harming. `predict_coat` (WarfareModel)
  clamps coat_toxin writes to +-128 — commit validation rejects
  out-of-range values, which silently failed `coat` on strong toxins.
- Emergent armor (spec 1.3): `lawutil::emergent_armor` scans the
  victim's `wearing` edges + wielded tool for items with
  hardness>=850 && density>=750000; pct=clamp(((h/10-80)+(d/10000-70))
  >>1, 0, 75) -> permille reduction (max 750). Applied in BOTH
  deliver_blow paths; shield pays integrity `absorbed/8`. No armor
  item class — `iron_blade` (h900 d7.8e6) is a 75% plate.
- Pollution (spec 2.1): `terrain.pollution` int32 0..1000 (save v24).
  `World::add_pollution` (public) writes + marks `pollution_cells_`
  dirty; `pollution_decay` fades dirty cells linearly 1/tick (batched,
  Euclid-exact). Producers: interact heat/smelt/process/combine (+20 at
  target pos) and detonations (E/8 per covered cell). Flora fruit
  regrowth `regen *= (1000 - poll/2)/1000`.
- Metabolic brain cost (spec 2.2): `drift_needs` adds a hunger tax from
  `brain_hunger_accum` (milli-permille, Euclid remainder like
  mind_brain_accum): overhead=(H*H)>>10 accumulated at overhead*100
  milli/tick = overhead/10 permille/tick. H=64 ~+0.4, H=128 ~+1.6
  permille/tick vs a ~1 baseline — the LITERAL spec rate (+4..16
  permille/tick) 5x'd the burn and collapsed the curriculum civ
  (alive=0); the /10 granularity keeps H^2 ordering and real selection
  pressure without breaking the survival floor.
- Structural mutation: `brain_child_genome` gives ~5% of offspring a
  +-8 hidden_size shift (snap_hidden clamps 8-aligned [32,128]);
  `remap_slow_hidden` re-lays the slow block — old synapses keep
  values, new rows/cols get hash-seeded weights. Save v25 (brain h up
  to 128; GRU h array widened).
- GenePool fitness (spec 2.3): heuristic (age+500*discovery+10*memory)
  REMOVED. viewer harvest_gene_pool + test score_world rank by
  offspring alive past species `adult_age` (*1e6) tie-broken by
  `scarcity_survived` milli-ticks (<=999999), which drift_needs
  accumulates while hunger/thirst >=950.
- Verified: 90465 checks, 0 failures; test_emergent_coevolution 54
  checks (detonation AOE+chain, coat->toxin_load, antidote scrub,
  armor comparison, pollution regrowth suppression + linear decay,
  H^2 hunger tax, hidden mutation, scarcity accrual, save/load hash).
  Capstone fingerprint changed (new laws alter dynamics) —
  state_hash=a99f86ff9e38fac2 at cycles=1200. seq==t1==t8 and
  dev==release bit-identical (parallel_think a7ff3016888ea075).

## Endurance / conditioning & Baldwin-effect genes (open-ended training)

- Model: any physical effort accrues `exertion` strain (milli-units);
  a FED `rest` converts it into `endurance` (permille 0..1000)
  supercompensation scaled by heritable `plasticity`. Disuse decays
  endurance toward the genetic `endurance_base` floor. NO swim/training
  verb exists — CL-1 must discover "train then rest" itself.
- `lawutil::charge_effort(w, entity, energy_pid, cost, result)` wraps
  `charge_energy`: energy cost is discounted by
  `effort_permille(e) = 1000 - endurance*350/1000` (up to -35% at
  endurance 1000), while `exertion += cost*8` accrues on the GROSS cost
  (unfit bodies train as hard as fit ones). Swapped into all physical
  call sites (Locomotion move/swim/dig, PhysiologyLaws exertion verbs,
  ResourceLaws gather/process, WarfareLaws combat/throw); social and
  cognitive costs keep plain `charge_energy`.
- `swim_stroke_cost` multiplies the final stroke cost by
  `effort_permille/1000` — conditioned bodies swim cheaper for free.
- `drift_needs`: baseline `fatigue` accrual rate `met/2000` is scaled
  by `(1000 - endurance*35/100)/1000` (up to -35%). Conditioning drift
  is batch-exact: `exertion` dissipates 400 milli-units/tick;
  `idle_ticks = dt - min(dt, ceil(ex0/400))` keeps dt=1xN identical to
  dt=N (strain shields disuse decay only while fresh); disuse uses
  `endurance_daccum` milli-permille (+20/idle tick -> 2 permille/100
  idle ticks) floored at `endurance_base`.
- `predict_rest` supercompensation: `gain_mp = ex*plasticity/10000`
  (milli-permille; plasticity clamped 0..3000, 1000 typical), quartered
  when hunger or thirst >=700 ("fed" gate); `endurance_credit` carries
  the sub-permille remainder; permille past the 1000 cap is discarded
  (a bout is absorbed, not banked). `exertion` zeroed on rest.
  `rest_recovery` fatigue relief scales `(1000 + endurance/2)/1000`
  (+50% at endurance 1000).
- Baldwin heredity: `endurance_base` and `plasticity` are `gene`
  loci in every species block (species.txt) and migrant template
  (influx.txt) — they recombine/mutate through the normal genome path.
  Trained `endurance` is a PROP, never a locus: offspring spawn at
  `endurance = clamp(endurance_base allele)` (BiologyLaws reproduce),
  so selection must re-earn conditioning each generation — the
  Baldwin bridge is genetic, not Lamarckian.
- Sensors (save v26): channels 112-114 appended (layout 0..111 frozen
  for brain-weight compatibility): ch112 = endurance permille,
  ch113 = `peril:deep_water` belief confidence, ch114 = `want_cross`
  belief confidence. kSensorChannels=115. Label channel 25 =
  endurance delta (permille * 127/1000). kLabelChannels=26.
- Verified: 91080 checks, 0 failures; test_conditioning 35 checks —
  effort discount + gross strain, fed/unfed rest gains + credit tail,
  plasticity scaling, disuse decay + strain-shielded idle, swim
  discount (~65%), Baldwin spawn-at-base, sensor tail, label ch25,
  save/load hash. seq==t1==t8=71add14b97b94f9c; dev==release capstone
  state_hash=d33ae5fcfa2e43b0 (brain input/output dims changed -> all
  brain weights re-seeded, fingerprint expected to move).
- GOTCHA fixed: BrainLayout's wm2 layer was hardcoded `25` rows while
  kLabelChannels grew to 26 — wm2_forward read/wrote 96 int8 PAST the
  layer into valw (OOB) and zero_bias/clamp_bias/bias-copy left
  wm2b[25] uninitialized. All wm2 row counts now use kLabelChannels
  (Brain.cpp layout, install, child-genome remap, mac accounting).

## Emergent culture, archaeology & tribal mythology (Engraved Engrams + Oral Doctrine)

- `AgentMind::DoctrineSlot` (max 4, Cognition.hpp): tribal beliefs/taboos —
  `trig_kind` 0=prop-threshold / 1=material / 2=synth-recipe / 3=kind-name,
  `verb` (-1 = any), `valence` -1000..+1000 (taboo vs reverence),
  `depth` = oral generations survived, `seed`/`last_tick`. Agent knowledge
  only — never World Truth.
- Seeding (`doctrine_from_event`, hooked into learn_from_event +
  witness_from_event): `detonation` ledger events -> flammability>=500
  taboo (valence -700/-900 scaled by integrity->0 deaths in ev.changes);
  `consume` events that reduced `toxin_load` -> sacred-material +
  synth-recipe reverence (+900); `self_plague`/`self_famine` fabricated
  events from drift_needs edge detection (infection_level>=800 /
  nutrition<=150, `docseed:` belief marker fires once).
- Oral drift (`doctrine_drift`, once per advance_ticks, period 150,
  Euclid `doctrine_accum`): calm (panic<200) same-tongue
  (tongue_kinship>700) kin within earshot share strongest slot;
  receiver copy gets depth+1 and +-5% hash-seeded valence jitter
  (telephone game). `doctrine_upsert` dedups on trigger+verb identity,
  evicts weakest |valence| when full.
- Behavioral bias (`doctrine_bias_for` in brain_decide): valence/4 scaled
  by (1000-panic)/1000 per matching (verb,target) candidate — soft additive
  score, returns 0 when actor hunger>900 (starvation overrides dogma).
- InscribedArtifact (SocialLaws predict_engrave): the spawned `inscription`
  entity gets `artifact_engrams` text prop — up to 4 `E|verb|charge|sigma|
  focus|synth|whHex|w1hHex|yHex` lines distilled from the author's top-4
  replay transitions (charge*4+sigma ranking, same as dream). Codec:
  `engram_encode/decode` in Cognition.cpp.
- Read assimilation (social_from_event read branch): after the existing
  comprehension gates, `artifact_engrams` decode -> per engram
  `brain_assimilate` (Brain.cpp): payload enters the replay ring
  (stratified replace) then `dream_replay_top4(store, slot, comp)` —
  the extracted dream helper now takes a scale_permille (1000 = natural
  sleep; dream deltas `d*scale/1000`). Comprehension: same/close tongue
  (kin>600) = 1000; foreign/dead = 250 + 200 if hidden>=80 + up to 300
  per prior `study:<insc>` reading (cap 750). Also upserts a
  comprehension-scaled episodic memory of `focus` and teaches
  `synth:<id>` DiscoveryRecords for synthesized recipes.
- Detonation trauma: `World::detonation_drift` now notifies minds like
  interact does — participants learn_from_event, in-sight minds
  witness_from_event (sorted sets, deterministic).
- Save format v27: per-mind `doctrine_accum` + `doctrines[]`
  (trig_prop by NAME); state_hash mixes both.
- Viewer: `myth_scan`/`llm_myth_drain` in viewer_main — DoctrineSlots at
  depth>=3 and artifact_engrams inscriptions get MYTH_TITLE=/SCRIPTURE=
  prompts; [MYTH] blocks append to saves/tribal_mythology.txt
  (myth_record_line format) + chronicle fact. Presentation only.
- Verified: test_culture_archaeology 46 checks — engrave payload round-
  trip, brain_assimilate dose-response (comp 0/250/1000 weight deltas),
  oral transmission depth+drift, taboo bias + hunger>900 override,
  save/load hash equality.

## Phase 19 — structural engineering, siege collapse & terrain conduction (save v28)

The engine has no excavation/wall grid, so load-bearing physics is adapted
onto `TerrainGrid` per-cell derived fields + enclosure footprints:

- Terrain fields (serialized v28, between `pollution` and `water`):
  `support_strength`/`overburden_load`/`conductivity` (i32, 0..1000).
  `World::refresh_one_cell` recomputes a cell from entities standing in it
  (Chebyshev cell membership, NOT proximity): support = max over
  `clamp((hardness*3 + density/2000)>>2, 100, 1000)` for materials with
  hardness>=600 (density is a FIXED prop — read `.i` accepting
  Integer|Fixed), rubble kind pins 350, entities with integrity<=0 and
  rubble are excluded from material support; conductivity = max material
  conductivity clamped <=1000 (only props >200 count). Enclosure
  `footprint_radius` marks covered cells -> overburden_load=240
  (`cover_cells_`, rebuilt lazily; `cover_sig_` detects enclosure death).
- Dirty sets are `std::map<key,tick>` — PENDING evaluations are live state
  (metabolize marks cells for the NEXT advance) so BOTH maps serialize in
  v28 after gen_cells_; on load they restore verbatim and `field_seeded_`
  is set true (fields already derived — no re-seed).
- `structural_drift`/`thermal_conduct_drift` run inside advance_ticks
  (batch-exact: per-sub-tick eval ordering identical to dt=1 xN).
  Collapse eval: excavated cell (sup==0) with ob>0 sums neighbor support
  `ss >> (d-1)` for Chebyshev d in 1..3, cap 1000; `total < ob` ->
  `cave_in` event: crush `(ob-total)*2` integrity + fatigue+150 +
  panic+300 to occupants, rubble entity (support 350), mark neighbours.
- `conduct_surge(p, volts)` (lightning/high-energy): deterministic BFS
  N,E,S,W <=16 hops over cells with conductivity>=400,
  `V_next=(V*cond)>>10`; victims take shock `V>>2` (+50% wet),
  fatigue `V>>1`, conductor heats `V>>4`; emits `conduct_surge` event.
- Detonation marks structural radius-4 + conductive marks per heated
  conductive cell, then executes queued surges post-event.
- Sensors: ch115 = structural_margin (`(total-ob)>>2` clamp +-127),
  ch116 = floor_conductivity (`cond>>3`); labels y[26]/y[27] same values
  so WM learns margin<0 -> catastrophe. kSensorChannels=117,
  kLabelChannels=28.
- Verified: test_structural_siege_physics 39 checks — unsupported roof
  collapse + rubble re-support, pillar grid stability, siege pillar kill
  -> secondary collapse, 6-cell heat chain vs stone control, 8-cell surge
  shock, save v28 round-trip + post-load advance hash equality.

## Phase 20 — CL-1 connectome brain (save v29, in progress)

The monolithic MLP/minGRU brain is REPLACED (Option B, no shadow mode) by a
12-module spiking network per brain.txt. Legacy weight blob, hidden-state
array, fast/anchor plasticity and WM1/WM2 are gone.

- `BrainNet` (include/simlab/BrainNet.hpp, src/BrainNet.cpp): integer-only
  LIF (membrane i16, syn_input i32 saturating, refractory, per-neuron
  threshold/reset/leak jitter via hash), CSR synapses, delay rings
  (kRingLen=16, synapse-index FIFO, overflow counted in dropped_kicks),
  uint64 spike masks + ctzll sparse iteration, multi-rate module
  scheduler (periods 1/2/4/8, event coalescing via pending_mask).
- Connectome is DATA-DRIVEN: `kBrainTracts[24]` table (src,dst,gain,
  density,delay,inh_permille) expanded at init from
  (world_seed, entity, genome). Synapses/weights are NEVER serialized —
  re-derived deterministically; only dynamic state (membranes,
  syn_input, refractory, module clocks, ring contents, tick, spikes,
  pending_mask, dropped_kicks) goes into save v29.
- `BrainGenome::slow` is now a 96-byte connectome PARAM block
  (kConnectomeBytes): lanes 0..11 = module populations (0..100),
  12=threshold code, 13=reset, 14=leak_shift, 15=refractory,
  16=ei_permille/8, 17=density_permille/8, 18..41=per-tract gain*2,
  42..95 reserved. `brainnet_params_of`/`brainnet_sanitize` decode/clamp.
  `hidden`/`lr_permille`/`trace_decay`/`mut_scale` remain as legacy
  hyper-gene fields (mut_scale still scales birth mutation + decide jitter).
- `BrainSlot` = {genome, net, last_action, pending, replay[16], tried[64],
  mac_*}. Memory buffers kept per spec: replay ring + tried ring are the
  procedural/episodic substrate; AgentMind stays the independent memory
  system. `Transition.wh[96]`/`w1h[64]` now carry engram patterns
  (hippocampus+PFC / sensory membrane readouts via engram_snapshot) so
  the archaeology/engraving pipeline (EngramPayload, SocialLaws) is
  unchanged.
- `brain_decide` = think-burst: sensor_encode -> inject Sensory Cortex
  (+Hypothalamus intero, +Cerebellum efference copy) -> 8 net.step() ->
  Motor Cortex first-32 membranes = verb logits, last-4 Association
  neurons = entity saliency -> known_actions mask + doctrine bias +
  invent bonus + hash jitter -> BrainChoice{verb,target,move_to,score}.
  Pure per-agent mutation; parallel_think safe (slots pre-created,
  disjoint nets — do NOT add shared-store counters inside decide;
  per-net `spikes` is the hashed diagnostic instead).
- `brain_pre`/`brain_post` hooks unchanged (World.cpp interact); post
  pushes replay + engram snapshot + tried-mark + surprise stats.
  Plasticity (STDP/reward) is Phase 6 — not yet implemented.
- Phases 3-5 (`BrainVital` in Brain.hpp, serialized in v29):
  `brain_vital_tick` mirrors NeuroState/props into homeostatic drives
  (hunger/thirst/fatigue/temp/stress/repro) + 7 integer neuromodulators
  `mod[]` (dopa/sero/norepi/achi/gaba/glutamate/cortisol, per-mod
  shift rates 3..6) + `emo[]` + `attn_gain[]` + `sleep_pressure`.
  `brain_attn_update` sets per-channel-group gains (visual/auditory/
  somatosensory/olfactory+gustatory/social) from threat+panic+arousal.
  `brain_decide`: ACh<400 -> deterministic hash noise on sensor
  channels; sensory channels injected scaled by attn_gain; intero
  channels 0-15 also drive Hypothalamus; last_action -> Cerebellum
  efference copy; emo[fear]>400 boosts strike/move logits by fear/3.
  `brain_post`: last_reward/sigma/charge; fear upsert on aversive
  (failed||sigma>=600||charge>=600) via fears[8] context traces +
  cortisol +120; cerebellar motor-error injection on "move"
  (perr = sigma-200, +300 failed, +150 stalled; Cerebellum perr/4,
  MotorCortex perr/8, one step); wm_verb/wm_conf working-memory
  write; "rest" -> sleep_pressure-250 + brain_consolidate (top-2
  replay rehearsed +40 charge, rest decay -1, prune sigma<100&&
  charge<20). fear_ctx_of(me,m) — NO action param (decide/post must
  produce identical ctx). temp_at guarded by terrain.contains (tests
  use empty-terrain worlds).
- GenePool: `entry_sane` requires slow.size()==kConnectomeBytes;
  gene_pool.bin kVersion=2 (v1 weight blobs rejected -> pool resets).
- Save v29: per-slot genome fields + slow blob + nn/nsyn + net clocks +
  neuron/module/ring state + replay/pending/tried. Load re-derives the
  connectome via net.init(world_seed,nid,params) and REJECTS on
  neuron/syn count mismatch. fmt 20..28 brain sections parse-and-discard
  (legacy MLP cannot map; brains regenerate lazily).
- Tests: test_neural_core (LIF/refractory/sparse propagation/determinism/
  scheduler/event coalescing/genome decode) + test_anatomical_modules
  (440-neuron Standard connectome, 24-tract coverage, decide contract,
  inheritance, v29 round-trip). The 7 legacy monolithic suites were
  removed; dependent suites (gene_pool/coevolution/culture/conditioning/
  parallel_think/invention/narrative) adapted to connectome APIs.
- Capstone hash is UNCHANGED (846c6d3eb0152463): autonomous_run does not
  enable brain_control, so world dynamics are untouched. Re-baseline only
  if a brain_control civilization baseline is added later.
- Phases 6-8 (`BrainCognition` + `dw` plasticity, serialized in v29):
  - Plasticity: `BrainNet::dw` int8 per synapse (effective weight =
    weight + dw*8, clamp +-kDwMax=96); plastic flags on local recurrence
    (except Brainstem/Hypothalamus) + tracts (except idx 7,8 autonomic).
    STDP in step(): causal LTP on kick_hist deliveries, anti-causal LTD
    on last_fire; eligibility = kick_hist[4] (tick<<24|syn_idx) +
    last_fire[], all transient. Params heritable via genome slow[42..44]
    (stdp_window/plastic_rate/reward_rate; int8 lanes cap rates at 508
    permille). Reward plasticity in brain_post: RPE = y[24] -
    exp_rew[verb] (per-verb EMA exp += rpe/8), aversive floor -200,
    dopamine gate stdp_gate = clamp(200+2*dopa). NOTE: reward and
    aversive hits land on the SAME eligibility trace — order matters in
    tests (potentiate before depress or they cancel).
  - Cognition: `brain_goals_update` each decide derives BrainGoal[8]
    from drives/emotion (hunger/thirst->consume, fatigue->rest,
    curiosity->invention verbs, social->verb12); goals bias verb totals
    (priority/8) but never auto-act; conflict = top-2 priority gap <120.
    PFC subdivisions = third-slices of PFC module membranes (dlPFC/vmPFC/
    OFC); OFC+conflict+curiosity boosts invention verbs.
  - Planning: `brain_rollout_score` = neural rollout (efference inject
    Motor+Cerebellum -> depth<=4 net.step -> membrane delta + exp_rew/8),
    read-only w.r.t. world; triggered by plan_trigger (set on
    aversive/sigma>=700 in post) OR conflict OR last_sigma>750 OR
    ACh<350; BYPASSED when panic>700||rage>700 (reflex). plan_ops bills
    neuron_count*depth MACs.
  - Language/social: `brain_observe(w,observer,actor,verb,valence,
    via_comm)` called from World witness path (in-range observers);
    familiarity +40/exposure, trust full-rate direct / half-rate
    hearsay, comm_rel ledger on via_comm. brain_post social_upsert on
    conspecific pm_target (trust by valence, communicate -> comm_rel +
    half-rate trust). Successful communicate bumps dw on
    plastic->Language and Language->MotorCortex synapses. decide biases
    social verbs by trust (w.tie_weight fallback), comm_rel<-200
    discounts communicate, lang_intent>200 boosts communicate.
    BrainSocial.key = hash(entity^const) — not reversible.
  - brain_state_hash mixes exp_rew/last_rpe/dw/cog.*; save v29 writes
    them all (dw as raw blob).
- Phases 9-11 (genetics/development, serialization/regression, AVX2/scale):
  - Genome slow[45]=mod_sens (/8 permille -> BrainNetParams.mod_sens_pm,
    scales per-tick neuromodulator pull in brain_vital_tick),
    slow[46]=rollout_budget (/8 permille -> rollout_budget_pm; gates
    planning frequency via deterministic hash(wseed^npc^tick)%1024,
    juveniles get x0.6), slow[47]=population profile (0=min 0.5x,
    1=std 1x, 2=full 1.5x pops, floor 4 — decoded in brainnet_params_of).
    Baldwin separation preserved: dw/memories never enter child genomes.
  - Age-dependent development (spec §23): brain_decide reads age/
    adult_age props once per burst; juvenile (<adult_age) sets
    net.plastic_scale_pm=1300 (hyper-plastic STDP + reward rates, both
    scaled inside BrainNet::step / brain_reward_plasticity), adults 1000.
    plastic_scale_pm is transient (re-derived per decide, not serialized).
  - AVX2: BrainNet::lif_module_avx2 (compiled only under __AVX2__, i.e.
    MODE=release -march=native) does the per-module LIF update 8-wide via
    SoA staging; avx_trunc_shr reproduces C++ trunc-toward-zero leak
    division exactly. Bit-identical to scalar — verified by
    test_neural_core (8) comparing full state + dw with avx2 on/off.
    net.avx2 flag toggles the path (transient).
  - LATENT BUG FIXED: connectome local-recurrence self-avoid used a
    do-while retrying the SAME hash salt — a self-collision looped
    forever (found via -O3/-O2 divergence hunt). Now a deterministic
    +1 shift; only affects the rare collision case.
  - LATENT BUG FIXED (dev!=release): brain_goals_update iterated ALL 8
    `Want wants[8]` slots although only `nw` were initialized — garbage
    verb/pri/org leaked into cog.goals, and the stack garbage differed
    between -O2 and -O3. Fixed by bounding the loop to `nw`. This was
    the sole cause of the release/dev brain_state_hash divergence;
    verified bit-identical state dumps after the fix.
  - Phase 10 verified: dev(-O2) == release(-O3 -flto -march=native)
    brain_state_hash, Scalar == AVX2 (BB_SCALAR=1), t1 == t8
    (parallel_think determinism) — all identical.
  - Benchmark: tools/brain_bench.cpp measures brain_decide throughput
    (parallel_think-style partitioning, world frozen so population is
    stable). Release build, 16 threads: ~14 us/NPC/round, ~72k
    decisions/s, linear 100->10k NPCs; ~203 KB brain state/NPC
    (synapses+dw dominate); save ~1ms/10k NPCs serialized, load ~3.8s.
  - Survival layer (viewer default on): `BrainSlot` transient fields
    `forage_id/pos/tick` + `home_pos/valid` (never serialized/hashed —
    re-derived). `brain_decide`: when max(drive_hunger,drive_thirst)>400,
    a need-weighted scan of AgentMind memory (`snapshot_food_nh` ->
    {nutrition,hydration} permille, water counts) picks the best edible
    by value*1000/(1000+isqrt(d2)/4); tgt==-3 marks consume/move
    candidates toward it, refreshed every 64 ticks at drive>700 else
    256. Scoring: consume in-reach gets `96 + rel/2000 + forage_drive`
    (homeostatic override — neural suppression of `consume` must not
    veto survival), out-of-reach -48; move toward food `drive/4 +
    rel/8000`, near-zero when already in reach. `force()` guarantees the
    -3/-4 candidates a top-kC slot (learned-failure logits can reach
    ~-12000). Homing (tgt==-4) at drive>550 walks to home_pos (first-seen
    pos, re-anchored to the feeding site on every successful consume in
    brain_post); bonus halved when a real forage target exists.
    `build_primordial` camp provisioning: per home, up to 12
    berry_bush/wild_grain on hash-derived annulus rings (skipping
    occupied cells) + up to 5 `water` stock entities on shore cells —
    deterministic integer offsets, no floats. Result: ~10-11/12 founders
    alive at cycle 300.
  - Mobility drives (same transient slot fields): `visit[16]` ring of
    recent decide positions -> staleness (entries within 24u) x satiety
    = explore_drive; scout candidate tgt==-5 aims ~340u away from the
    ring centroid, clamped to 450u of home_pos, gated by
    explore>350 && forage_drive<350 (roaming yields to ANY need).
    Forage probe tgt==-7: forage_drive>400 with NO remembered edible ->
    deterministic expanding ring (kProbeDirs, radius 96..288) around
    home_pos. Social approach tgt==-6: emo[kBEmoAttachment] (now derived
    from mean familiarity+trust in vital_tick) + familiarity mass =
    social_drive; nearest remembered conspecific (find_mind scan, 64-tick
    cache) pulls move when none in near[] and 200<d<800.
  - LATENT BUG FIXED: snapshot_food_nh treated anatomy parts
    ("grazer/torso", contained=true) as food — predict_consume skips
    contained entities so consume failed forever while thirst climbed.
    Now excluded via contained prop (or "species/part" kind fallback).
  - Leash removed + social-cost RPE: scout tgt==-5 is unclamped (migration
    is legitimate; home_pos re-anchors at last successful consume).
    brain_post folds penalties into `actual` before RPE: ev.failed -> -60
    (metabolic waste); unprovoked strike on a living conspecific ->
    empathy-scaled negative ((400+empathy_pm)*(300+bond/2)/1000) where
    empathy = genome.slow[48]*8 (heritable, 0..1016) and bond =
    trust+familiarity; self-defense (panic|rage>500) exempt. Attacker also
    gets an amygdala fear trace on the victim's material ctx.
    brain_observe gained a `target` param: witnessed conspecific strike ->
    extra -40 trust on the actor + fear trace at observer ctx.
- SunnyChronicle (src/SunnyChronicle.cpp, include/simlab/SunnyChronicle.hpp):
  era-boundary (default 500 ticks) literary historian -> Qwen via
  NarrativeHost -> saves/sunnyworld_chronicle.md. READ-ONLY on World (no
  RNG, no mutation, outside state_hash). Extractor: ledger cursor
  (lower_bound, O(log n) per call), salience-scored moments, alive-set
  diff for births/deaths, terrain biome sample, enclosure/language
  counts, top-4 brain slots by drama (dominant emo, fear traces, min
  trust, migration distance), new SynthRecords. Rolling ~3-sentence tail
  feeds [Previous passage]. Config: era_ticks/out_path/language/
  top_moments. Wired in viewer_main poll loop; headless callers invoke
  tick(w, &host) per cycle. Raw fact fallback when host inactive.
- NarrativeHost fixes: n_batch/n_ubatch now = n_ctx (was 512 — prompts
  >512 tokens silently failed generate()); submit_prompt gained optional
  max_new override + KV-window budget clamp.

## Android build (arm64-v8a APK)

- Toolchain installed under `~/android-sdk` (platforms android-35/36,
  build-tools 35/36, ndk;27.2.12479018) + cmake at /tmp/cmake-*/bin/cmake
  (or `CMAKE=`). Host compiler lives in `~/toolchain/bin` (g++/make) —
  export PATH before `make`.
- `android/build.sh` builds three native pieces into
  `android/app/src/main/jniLibs/arm64-v8a/`:
  llama.cpp (`third_party/llama.cpp`, vendored copy of the lang-host
  source) -> libllama.so+libggml*.so; SDL3 (`third_party/SDL-main`,
  shared, vulkan/gpu off) -> libSDL3.so; and libmain.so = engine
  (`src/*.cpp` + `src/render/*.cpp` + `src/render/sdl/*.cpp`) + imgui
  (sdl3/renderer3 backends) compiled with the NDK clang++.
- `android/` is a Gradle project derived from SDL3's android-project:
  `SunnyworldActivity extends SDLActivity` extracts `assets/data/` to
  internal storage and preloads `llama`; `getLibraries()` =
  SDL3/llama/main. SDLActivity dlsyms `SDL_main` in libmain.so —
  viewer_main.cpp exports it under `#ifdef __ANDROID__`.
- Code portability notes: NDK libc++ lacks `std::jthread` (use
  `std::thread`) and `std::chrono::clock_cast` (manual epoch-offset
  conversion in viewer_hud.cpp slot_info). Android paths: data dir and
  LLM model resolve via `SDL_GetAndroidInternal/ExternalStoragePath`
  (viewer_main.cpp, viewer_mind.cpp, both `#ifdef __ANDROID__`).
- LLM on Android: libllama is a DT_NEEDED of libmain so NarrativeHost's
  bare-sonname dlopen finds it (lib_dir=""). Bundled model:
  `qwen2.5-0.5b-instruct-q4_k_m.gguf` (~468 MB) sits in
  `android/app/src/main/assets/llm/` and is extracted once to internal
  storage `models/` by SunnyworldActivity (size-checked, no re-copy).
  viewer_mind scans internal THEN external `models/` dirs and picks the
  lexicographically-first *.gguf — no hardcoded filename; adb push of any
  GGUF to `/sdcard/Android/data/org.libsdl.app.sunnyworld/files/models/`
  also works. The 1.5B desktop model stays at
  `third_party/models/qwen2.5-1.5b-instruct-q4_k_m.gguf`.
- Build APK: `cd android && ANDROID_HOME=~/android-sdk ./gradlew
  assembleDebug` -> `android/app/build/outputs/apk/debug/app-debug.apk`.

## Species Studio / user-species overlay

- `data/species.txt` stays the base layer; user species live in
  `<data_dir>/user_species.txt` plus every `*.txt` in
  `<data_dir>/user_species/` (merged in sorted-filename order at
  `load_content`, ids appended deterministically after base defs).
- `species_def_to_text(def, props, materials)` (Species.cpp) serializes a
  SpeciesDef back to the species.txt line format — the editor's export and
  round-trip path. Returns "" for anything the format can't express
  (keyword-colliding prop names, multi-word text, non-Text/Integer
  body_part extras, out-of-range values) — callers treat "" as
  not-exportable, never as empty.
- `World::define_species(def)` = insert-or-replace by name via
  `SpeciesRegistry::upsert` (id stable across edits); COW keeps clones on
  the old registry. `World::load_user_species(path)` merges a whole file
  all-or-nothing (rejects duplicates).
- Viewer: View popup -> "Species Studio". Edits a viewer-side
  `SpeciesDef` draft only; "Register in world + spawn pack" posts
  `define_species` + `create_entity`/`build_anatomy` on the sim thread;
  "Export .txt" writes `user_species/<name>.txt` for the NEXT load.
  Registry snapshots for pickers are rebuilt under the world lock in
  `build_species_studio` (poll_world), never read live on the UI thread.
