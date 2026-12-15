//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/GeoCallCounters.cc
//---------------------------------------------------------------------------//
#include "GeoCallCounters.hh"

#include <array>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <tuple>
#include <nlohmann/json.hpp>

#include "corecel/Config.hh"

#include "corecel/Assert.hh"
#include "corecel/cont/Range.hh"
#include "corecel/io/EnumStringMapper.hh"
#include "corecel/io/JsonPimpl.hh"
#include "corecel/sys/Environment.hh"
#include "geocel/VolumeParams.hh"

#if CELERITAS_CORE_GEO == CELERITAS_CORE_GEO_VECGEOM \
    && __has_include(<VecGeom/navigation/SolidCounters.h>)
#    include <VecGeom/navigation/SolidCounters.h>
#endif
#ifdef VECGEOM_SOLID_COUNTERS
#    define CELER_VECGEOM_SOLID_COUNTERS 1
#else
#    define CELER_VECGEOM_SOLID_COUNTERS 0
#endif

namespace celeritas
{
namespace
{
//---------------------------------------------------------------------------//
constexpr std::size_t num_calls = static_cast<std::size_t>(GeoCall::size_);
constexpr std::size_t num_categories
    = static_cast<std::size_t>(GeoCallCategory::size_);

//! Global table of counters, shared by all host threads
using AtomicTable
    = std::array<std::atomic<std::size_t>, num_categories * num_calls>;

AtomicTable& global_table()
{
    static AtomicTable table{};
    return table;
}

std::size_t to_index(GeoCallCategory cat, GeoCall call)
{
    return static_cast<std::size_t>(cat) * num_calls
           + static_cast<std::size_t>(call);
}

#if CELER_VECGEOM_SOLID_COUNTERS
static_assert(static_cast<int>(GeoCallCategory::size_)
                  <= vecgeom::kNumSolidCounterTags,
              "too many categories for VecGeom solid counter tags");

//! Write the VecGeom solid query counts: category -> query -> count
nlohmann::json vecgeom_solid_counts_json()
{
    auto obj = nlohmann::json::object();
    for (auto cat : range(GeoCallCategory::size_))
    {
        auto counts = vecgeom::GetSolidCounters(static_cast<int>(cat));
        auto calls = nlohmann::json::object();
        for (auto i : range(static_cast<int>(vecgeom::SolidCall::kNumCalls)))
        {
            calls[vecgeom::SolidCallName(static_cast<vecgeom::SolidCall>(i))]
                = counts[i];
        }
        obj[to_cstring(cat)] = std::move(calls);
    }
    return obj;
}
#endif

//---------------------------------------------------------------------------//
// DETAILED COUNTING
//---------------------------------------------------------------------------//
using SolidArray = std::array<std::size_t, 6>;

//! Lower edges (MeV) of the detailed energy bins; the first bin starts at 0
constexpr double energy_bin_edges[] = {0, 1e-1, 1, 1e1, 1e2, 1e3};
constexpr int num_energy_bins = std::size(energy_bin_edges);

//! Accumulated queries and the solid calls they made
struct DetailEntry
{
    std::size_t calls{0};
    SolidArray solid{};
};

//! Key: category, call, volume ID (or energy bin)
using DetailKey = std::tuple<int, int, std::size_t>;

struct DetailTables
{
    std::mutex mutex;
    std::map<DetailKey, DetailEntry> by_volume;
    std::map<DetailKey, DetailEntry> by_energy;
};

DetailTables& detail_tables()
{
    static DetailTables tables;
    return tables;
}

//! Snapshot of the solid counters for one category
SolidArray solid_counts([[maybe_unused]] GeoCallCategory cat)
{
#if CELER_VECGEOM_SOLID_COUNTERS
    auto counts = vecgeom::GetSolidCounters(static_cast<int>(cat));
    SolidArray result;
    for (auto i : range(result.size()))
    {
        result[i] = counts[i];
    }
    return result;
#else
    return {};
#endif
}

//! Names of the solid calls in the detailed output
constexpr char const* solid_names[] = {"Contains",
                                       "Inside",
                                       "SafetyToOut",
                                       "SafetyToIn",
                                       "DistanceToOut",
                                       "DistanceToIn"};

//! Write one detail entry
nlohmann::json to_json_entry(DetailKey const& key, DetailEntry const& e)
{
    auto [cat, call, idx] = key;
    auto obj = nlohmann::json::object({
        {"category", to_cstring(static_cast<GeoCallCategory>(cat))},
        {"call", to_cstring(static_cast<GeoCall>(call))},
        {"calls", e.calls},
    });
    if (CELER_VECGEOM_SOLID_COUNTERS)
    {
        auto solid = nlohmann::json::object();
        for (auto i : range(e.solid.size()))
        {
            solid[solid_names[i]] = e.solid[i];
        }
        obj["solid"] = std::move(solid);
    }
    return obj;
}

//---------------------------------------------------------------------------//
}  // namespace

//---------------------------------------------------------------------------//
/*!
 * Whether detailed counting is enabled.
 *
 * This is set once per run from the \c CELER_GEO_COUNTERS_DETAIL environment
 * variable (default off). Detailed counting adds a lock and map lookup to each
 * query, so timing results are not meaningful when it is on.
 */
bool geo_call_detail_enabled()
{
    static bool const result
        = getenv_flag("CELER_GEO_COUNTERS_DETAIL", false).value;
    return result;
}

//---------------------------------------------------------------------------//
/*!
 * Index of the energy bin used by detailed counting.
 */
int geo_call_energy_bin(real_type energy_mev)
{
    int bin = 0;
    while (bin + 1 < num_energy_bins && energy_mev >= energy_bin_edges[bin + 1])
    {
        ++bin;
    }
    return bin;
}

//---------------------------------------------------------------------------//
/*!
 * Snapshot the solid counters before the query.
 */
GeoCallDetailScope::GeoCallDetailScope(
    GeoCallCategory cat, GeoCall call, VolumeId volume, real_type energy_mev)
    : cat_{cat}
    , call_{call}
    , volume_{volume}
    , ebin_{geo_call_energy_bin(energy_mev)}
    , solid_before_{solid_counts(cat)}
{
}

//---------------------------------------------------------------------------//
/*!
 * Record the query and the solid calls made since construction.
 */
GeoCallDetailScope::~GeoCallDetailScope()
{
    DetailEntry delta;
    delta.calls = 1;
    auto after = solid_counts(cat_);
    for (auto i : range(after.size()))
    {
        delta.solid[i] = after[i] - solid_before_[i];
    }

    auto add = [&delta](DetailEntry& e) {
        e.calls += delta.calls;
        for (auto i : range(e.solid.size()))
        {
            e.solid[i] += delta.solid[i];
        }
    };

    auto& tables = detail_tables();
    std::lock_guard<std::mutex> lock{tables.mutex};
    int cat = static_cast<int>(cat_);
    int call = static_cast<int>(call_);
    std::size_t vol = volume_ ? volume_.unchecked_get() : std::size_t(-1);
    add(tables.by_volume[{cat, call, vol}]);
    add(tables.by_energy[{cat, call, static_cast<std::size_t>(ebin_)}]);
}

//---------------------------------------------------------------------------//
/*!
 * Increment the global counter for a geometry call.
 *
 * This uses relaxed atomics so that it can be called from multiple host
 * threads (e.g., OpenMP event parallelism) without data races.
 */
void count_geo_call(GeoCallCategory cat, GeoCall call)
{
    CELER_EXPECT(cat != GeoCallCategory::size_ && call != GeoCall::size_);
    global_table()[to_index(cat, call)].fetch_add(1, std::memory_order_relaxed);
#if CELER_VECGEOM_SOLID_COUNTERS
    // Attribute the solid queries made by the forwarded call to this category
    vecgeom::SetSolidCounterTag(static_cast<int>(cat));
#endif
}

//---------------------------------------------------------------------------//
/*!
 * Reset all global geometry call counters to zero.
 */
void reset_geo_call_counts()
{
    for (auto& c : global_table())
    {
        c.store(0, std::memory_order_relaxed);
    }
#if CELER_VECGEOM_SOLID_COUNTERS
    vecgeom::ResetSolidCounters();
#endif
    auto& tables = detail_tables();
    std::lock_guard<std::mutex> lock{tables.mutex};
    tables.by_volume.clear();
    tables.by_energy.clear();
}

//---------------------------------------------------------------------------//
/*!
 * Get a snapshot of the global geometry call counters.
 */
GeoCallTable get_geo_call_counts()
{
    GeoCallTable result;
    for (auto cat : range(GeoCallCategory::size_))
    {
        for (auto call : range(GeoCall::size_))
        {
            result[cat][call] = global_table()[to_index(cat, call)].load(
                std::memory_order_relaxed);
        }
    }
    return result;
}

//---------------------------------------------------------------------------//
/*!
 * Get a string corresponding to a geometry call.
 */
char const* to_cstring(GeoCall value)
{
    static EnumStringMapper<GeoCall> const to_cstring_impl{
        "initialize",
        "find_next_step",
        "find_safety",
        "move_internal",
        "move_to_boundary",
        "cross_boundary",
        "set_dir",
    };
    return to_cstring_impl(value);
}

//---------------------------------------------------------------------------//
/*!
 * Get a string corresponding to a geometry call category.
 */
char const* to_cstring(GeoCallCategory value)
{
    static EnumStringMapper<GeoCallCategory> const to_cstring_impl{
        "charged",
        "neutral",
        "optical",
    };
    return to_cstring_impl(value);
}

namespace
{
// Write the detailed tables (defined below)
nlohmann::json detail_json(VolumeParams const* volumes);
}  // namespace

//---------------------------------------------------------------------------//
/*!
 * Write the counters as nested objects: source -> category -> call -> count.
 *
 * The \c track_view source counts calls to the Celeritas geometry track view.
 * If the core geometry is a VecGeom build with \c VECGEOM_SOLID_COUNTERS, the
 * \c vecgeom source counts the solid queries made by its BVH navigator.
 */
void GeoCallCountersOutput::output(JsonPimpl* j) const
{
    auto counts = get_geo_call_counts();
    auto track_view = nlohmann::json::object();
    for (auto cat : range(GeoCallCategory::size_))
    {
        auto calls = nlohmann::json::object();
        for (auto call : range(GeoCall::size_))
        {
            calls[to_cstring(call)] = counts[cat][call];
        }
        track_view[to_cstring(cat)] = std::move(calls);
    }
    auto obj = nlohmann::json::object({{"track_view", std::move(track_view)}});
#if CELER_VECGEOM_SOLID_COUNTERS
    obj["vecgeom"] = vecgeom_solid_counts_json();
#endif
    if (geo_call_detail_enabled())
    {
        obj["detail"] = detail_json(volumes_.get());
    }
    j->obj = std::move(obj);
}

//---------------------------------------------------------------------------//
/*!
 * Write the detailed tables.
 *
 * \c by_volume entries are labeled by the volume the track was in when it
 * made the query (for a boundary crossing, the volume being exited), with the
 * number of daughters of that volume if volume metadata is available.
 * \c by_energy entries are labeled by the lower edge of their kinetic energy
 * bin in MeV.
 */
namespace
{
nlohmann::json detail_json(VolumeParams const* volumes)
{
    auto& tables = detail_tables();
    std::lock_guard<std::mutex> lock{tables.mutex};

    auto by_volume = nlohmann::json::array();
    for (auto const& [key, entry] : tables.by_volume)
    {
        auto obj = to_json_entry(key, entry);
        auto vol = std::get<2>(key);
        if (vol == std::size_t(-1))
        {
            obj["volume"] = nullptr;
        }
        else
        {
            obj["volume"] = vol;
            if (volumes && vol < volumes->num_volumes())
            {
                VolumeId vid{static_cast<VolumeId::size_type>(vol)};
                obj["label"] = to_string(volumes->volume_labels().at(vid));
                obj["daughters"] = volumes->children(vid).size();
            }
        }
        by_volume.push_back(std::move(obj));
    }

    auto by_energy = nlohmann::json::array();
    for (auto const& [key, entry] : tables.by_energy)
    {
        auto obj = to_json_entry(key, entry);
        obj["energy_lo"] = energy_bin_edges[std::get<2>(key)];
        by_energy.push_back(std::move(obj));
    }

    return nlohmann::json::object({{"by_volume", std::move(by_volume)},
                                   {"by_energy", std::move(by_energy)}});
}
}  // namespace

//---------------------------------------------------------------------------//
}  // namespace celeritas
