# Single Simulation Thread Queue Boundary (R-Plan v2 WP2.6)

## Ownership Invariant
1. `ccb::sim::WorldRuntime` and all mutable L1 (`src/core/`, `src/protocol/`, `src/sim/`,
   and promoted L1 directories in `ai/refactor/l1-promoted-domains.txt`) state are owned
   exclusively by the single simulation thread (`WorldRuntime::owner_thread_token()`).
2. Read-only `ccb::sim::ContentDatabase` and pure-value `ccb::sim::SimConfig` may be
   shared across threads only after `ContentDatabase::freeze()` completes.
3. Network transport threads, UI/menu loops, and future 3D render workers MUST NEVER:
   - Include `<thread>`, `<mutex>`, `<shared_mutex>`, or `thread_pool.h` inside L0/L1.
   - Hold raw or borrowed pointers/references to `WorldRuntime`, `SimulationRegion`,
     `map`, `Character`, `Creature`, `item`, or `vehicle`.
   - Mutate or query live L1 world state outside the simulation thread.
4. Cross-thread communication occurs strictly via value-type queues (`Cmd` envelopes in
   `WorldViewSnapshot` / `DomainEvent` value copies, matching `mp_world_session.h`).

## Enforcement
- `tools/agent/check_arch_boundaries.py` enforces the ban on `<thread>`, `<mutex>`,
  `<shared_mutex>`, `thread_pool.h`, `std::thread`, `std::jthread`, `std::async`,
  `std::mutex`, and `std::shared_mutex` in `src/core/`, `src/protocol/`, `src/sim/`,
  and every directory listed in `ai/refactor/l1-promoted-domains.txt`.
- `tools/agent/check_arch_boundaries.py` rejects `legacy_runtime()` calls outside
  `ai/refactor/legacy-runtime-allowlist.txt`.
