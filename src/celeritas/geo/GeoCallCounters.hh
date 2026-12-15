//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/GeoCallCounters.hh
//! \sa test/celeritas/geo/GeoCallCounters.test.cc
//---------------------------------------------------------------------------//
#pragma once

#include <cstddef>

#include "corecel/cont/EnumArray.hh"
#include "corecel/io/OutputInterface.hh"

namespace celeritas
{
//---------------------------------------------------------------------------//
// TYPES
//---------------------------------------------------------------------------//
//! Geometry track view operation being counted
enum class GeoCall
{
    initialize,
    find_next_step,
    find_safety,
    move_internal,
    move_to_boundary,
    cross_boundary,
    set_dir,
    size_
};

//! Category of the track performing the geometry operation
enum class GeoCallCategory
{
    charged,
    neutral,
    optical,
    size_
};

//! Snapshot of the global geometry call counters
using GeoCallTable
    = EnumArray<GeoCallCategory, EnumArray<GeoCall, std::size_t>>;

//---------------------------------------------------------------------------//
// FREE FUNCTIONS
//---------------------------------------------------------------------------//

// Increment the global counter for a geometry call (host only, thread safe)
void count_geo_call(GeoCallCategory, GeoCall);

// Reset all global geometry call counters to zero
void reset_geo_call_counts();

// Get a snapshot of the global geometry call counters
GeoCallTable get_geo_call_counts();

// Get a string corresponding to a geometry call
char const* to_cstring(GeoCall);

// Get a string corresponding to a geometry call category
char const* to_cstring(GeoCallCategory);

//---------------------------------------------------------------------------//
/*!
 * Write the global geometry call counters as diagnostic output.
 *
 * The counts are read when the output is written, so this should be inserted
 * into the output registry at any point before the end of the run.
 */
class GeoCallCountersOutput final : public OutputInterface
{
  public:
    //! Category of data to write
    Category category() const final { return Category::result; }

    //! Key for the entry inside the category
    std::string_view label() const final { return "geo-counters"; }

    // Write output to the given JSON object
    void output(JsonPimpl*) const final;
};

//---------------------------------------------------------------------------//
}  // namespace celeritas
