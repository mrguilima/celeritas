//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/GeoCallCounters.hh
//! \sa test/celeritas/geo/GeoCallCounters.test.cc
//---------------------------------------------------------------------------//
#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "corecel/Macros.hh"
#include "corecel/Types.hh"
#include "corecel/cont/EnumArray.hh"
#include "corecel/io/OutputInterface.hh"
#include "geocel/Types.hh"

namespace celeritas
{
class VolumeParams;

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

// Whether per-volume/per-energy counting is enabled (CELER_GEO_COUNTERS_DETAIL)
bool geo_call_detail_enabled();

// Index of the energy bin used by detailed counting
int geo_call_energy_bin(real_type energy_mev);

//---------------------------------------------------------------------------//
/*!
 * Record one geometry query in the detailed (per-volume, per-energy) tables.
 *
 * Construct immediately before forwarding a query to the geometry and destroy
 * immediately after: the solid queries made by VecGeom in between (if VecGeom
 * counts them) are attributed to the query. This attribution is exact only
 * when a single thread is navigating.
 */
class GeoCallDetailScope
{
  public:
    // Snapshot the solid counters before the query
    GeoCallDetailScope(GeoCallCategory cat,
                       GeoCall call,
                       VolumeId volume,
                       real_type energy_mev);

    // Record the query and its solid calls
    ~GeoCallDetailScope();

    CELER_DELETE_COPY_MOVE(GeoCallDetailScope);

  private:
    GeoCallCategory cat_;
    GeoCall call_;
    VolumeId volume_;
    int ebin_;
    std::array<std::size_t, 6> solid_before_;
};

//---------------------------------------------------------------------------//
/*!
 * Write the global geometry call counters as diagnostic output.
 *
 * The counts are read when the output is written, so this should be inserted
 * into the output registry at any point before the end of the run. If
 * detailed counting is enabled, the per-volume table uses the volume
 * metadata (if given) for labels and numbers of daughters.
 */
class GeoCallCountersOutput final : public OutputInterface
{
  public:
    //! Construct, optionally with volume metadata for detailed output
    explicit GeoCallCountersOutput(
        std::shared_ptr<VolumeParams const> volumes = nullptr)
        : volumes_{std::move(volumes)}
    {
    }

    //! Category of data to write
    Category category() const final { return Category::result; }

    //! Key for the entry inside the category
    std::string_view label() const final { return "geo-counters"; }

    // Write output to the given JSON object
    void output(JsonPimpl*) const final;

  private:
    std::shared_ptr<VolumeParams const> volumes_;
};

//---------------------------------------------------------------------------//
}  // namespace celeritas
