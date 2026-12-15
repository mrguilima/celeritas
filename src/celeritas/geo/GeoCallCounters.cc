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

#include "corecel/Assert.hh"
#include "corecel/cont/Range.hh"
#include "corecel/io/EnumStringMapper.hh"
#include "corecel/io/JsonPimpl.hh"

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
 * Write the counters as a nested object: category -> call -> count.
 */
void GeoCallCountersOutput::output(JsonPimpl* j) const
{
    auto counts = get_geo_call_counts();
    auto obj = nlohmann::json::object();
    for (auto cat : range(GeoCallCategory::size_))
    {
        auto calls = nlohmann::json::object();
        for (auto call : range(GeoCall::size_))
        {
            calls[to_cstring(call)] = counts[cat][call];
        }
        obj[to_cstring(cat)] = std::move(calls);
    }
    j->obj = std::move(obj);
}

//---------------------------------------------------------------------------//
}  // namespace celeritas
