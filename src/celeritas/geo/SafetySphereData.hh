//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/SafetySphereData.hh
//! \sa test/celeritas/geo/SafetySphere.test.cc
//---------------------------------------------------------------------------//
#pragma once

#include "corecel/Macros.hh"
#include "corecel/Types.hh"
#include "corecel/cont/Array.hh"
#include "corecel/data/Collection.hh"
#include "corecel/data/CollectionAlgorithms.hh"

namespace celeritas
{
//---------------------------------------------------------------------------//
/*!
 * Per-track cached safety sphere.
 *
 * Each track slot stores the center and radius of the last isotropic safety
 * sphere computed for it: every point within \c radius of \c center is inside
 * the track's current volume. A zero radius means no valid sphere.
 *
 * Empty collections mean that safety sphere caching is disabled.
 *
 * If \c refresh_factor is positive, charged tracks may compute a new sphere
 * before a distance-to-boundary query that the current sphere does not cover,
 * searching up to \c refresh_factor times the query distance (see
 * \c SafetySphereGeoTrackView ).
 */
template<Ownership W, MemSpace M>
struct SafetySphereStateData
{
    //// TYPES ////

    template<class T>
    using StateItems = StateCollection<T, W, M>;

    //// DATA ////

    StateItems<Real3> center;
    StateItems<real_type> radius;

    //! Safety search distance relative to the query distance (0: no refresh)
    real_type refresh_factor{0};
    //! Refresh only if the previous sphere could hold the query
    bool refresh_roomy{false};

    //// METHODS ////

    //! Whether the data are consistent (empty means disabled)
    explicit CELER_FUNCTION operator bool() const
    {
        return center.size() == radius.size();
    }

    //! Whether caching is enabled
    CELER_FUNCTION bool enabled() const { return !radius.empty(); }

    //! State size
    CELER_FUNCTION TrackSlotId::size_type size() const
    {
        return radius.size();
    }

    //! Assign from another set of data
    template<Ownership W2, MemSpace M2>
    SafetySphereStateData& operator=(SafetySphereStateData<W2, M2>& other)
    {
        CELER_EXPECT(other);
        center = other.center;
        radius = other.radius;
        refresh_factor = other.refresh_factor;
        refresh_roomy = other.refresh_roomy;
        return *this;
    }
};

//---------------------------------------------------------------------------//
/*!
 * Resize and invalidate the safety spheres (zero size disables caching).
 */
template<MemSpace M>
inline void resize(SafetySphereStateData<Ownership::value, M>* data,
                   size_type size)
{
    CELER_EXPECT(data);
    resize(&data->center, size);
    resize(&data->radius, size);
    if (size > 0)
    {
        fill(real_type{0}, &data->radius);
    }
}

//---------------------------------------------------------------------------//
}  // namespace celeritas
