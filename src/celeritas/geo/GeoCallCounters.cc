//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/GeoCallCounters.cc
//---------------------------------------------------------------------------//
#include "GeoCallCounters.hh"

#include <array>
#include <atomic>
#include <nlohmann/json.hpp>

#include "corecel/Config.hh"

#include "corecel/Assert.hh"
#include "corecel/cont/Range.hh"
#include "corecel/io/EnumStringMapper.hh"
#include "corecel/io/JsonPimpl.hh"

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
}  // namespace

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
    j->obj = std::move(obj);
}

//---------------------------------------------------------------------------//
}  // namespace celeritas
