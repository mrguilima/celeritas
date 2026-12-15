//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/SafetySphereView.hh
//! \sa test/celeritas/geo/SafetySphere.test.cc
//---------------------------------------------------------------------------//
#pragma once

#include "corecel/Assert.hh"
#include "corecel/Macros.hh"
#include "corecel/Types.hh"
#include "corecel/math/ArrayOperators.hh"
#include "corecel/math/ArrayUtils.hh"

#include "SafetySphereData.hh"

namespace celeritas
{
//---------------------------------------------------------------------------//
/*!
 * Access a track's cached safety sphere.
 *
 * The sphere \f$ (\mathbf{c}, r) \f$ is the region known to be inside the
 * track's current volume. A ball of radius \f$ d \f$ about \f$ \mathbf{x} \f$
 * is entirely inside the sphere if
 * \f[
   |\mathbf{x} - \mathbf{c}|^2 \le (r - d)^2, \quad r \ge d \,,
 * \f]
 * in which case no boundary lies within \f$ d \f$ of \f$ \mathbf{x} \f$:
 * - any straight segment (or curved path) of length \f$ \le d \f$ starting
 *   at \f$ \mathbf{x} \f$ stays inside the current volume, and
 * - the isotropic safety at \f$ \mathbf{x} \f$ is at least \f$ d \f$.
 *
 * If caching is disabled (empty state), the sphere never contains anything
 * and updates are ignored.
 */
class SafetySphereView
{
  public:
    //!@{
    //! \name Type aliases
    using StateRef = NativeRef<SafetySphereStateData>;
    //!@}

  public:
    // Construct from state data and track slot
    inline CELER_FUNCTION SafetySphereView(
        StateRef const& states, TrackSlotId tid, bool allow_refresh = false);

    //! Whether caching is enabled
    CELER_FUNCTION bool enabled() const { return states_.enabled(); }

    // Whether a ball of radius dist about pos is inside the sphere
    inline CELER_FUNCTION bool contains(Real3 const& pos, real_type dist) const;

    // Store a new sphere
    inline CELER_FUNCTION void update(Real3 const& center, real_type radius);

    // Invalidate the sphere
    inline CELER_FUNCTION void reset();

    // Radius of the cached sphere (zero if invalid or disabled)
    inline CELER_FUNCTION real_type radius() const;

    // Safety search distance factor for a refresh (zero if not allowed)
    inline CELER_FUNCTION real_type refresh_factor() const;

    // Whether a refresh at pos is worthwhile
    inline CELER_FUNCTION bool should_refresh(Real3 const& pos,
                                              real_type dist) const;

  private:
    StateRef const& states_;
    TrackSlotId tid_;
    bool allow_refresh_;
};

//---------------------------------------------------------------------------//
// INLINE DEFINITIONS
//---------------------------------------------------------------------------//
/*!
 * Construct from state data and track slot.
 */
CELER_FUNCTION SafetySphereView::SafetySphereView(
    StateRef const& states, TrackSlotId tid, bool allow_refresh)
    : states_(states), tid_(tid), allow_refresh_(allow_refresh)
{
    CELER_EXPECT(!states_.enabled() || tid_ < states_.size());
}

//---------------------------------------------------------------------------//
/*!
 * Whether a ball of radius \c dist about \c pos is inside the sphere.
 */
CELER_FUNCTION bool SafetySphereView::contains(Real3 const& pos,
                                               real_type dist) const
{
    CELER_EXPECT(dist >= 0);
    if (!this->enabled())
    {
        return false;
    }
    real_type const lim = states_.radius[tid_] - dist;
    if (!(lim > 0))
    {
        // Also rejects an invalid (zero-radius) sphere
        return false;
    }
    Real3 const delta = pos - states_.center[tid_];
    return dot_product(delta, delta) <= lim * lim;
}

//---------------------------------------------------------------------------//
/*!
 * Store a new sphere centered at \c center (usually the track position).
 */
CELER_FUNCTION void SafetySphereView::update(Real3 const& center,
                                             real_type radius)
{
    CELER_EXPECT(radius >= 0);
    if (this->enabled())
    {
        states_.center[tid_] = center;
        states_.radius[tid_] = radius;
    }
}

//---------------------------------------------------------------------------//
/*!
 * Invalidate the sphere (e.g., after a volume change).
 */
CELER_FUNCTION void SafetySphereView::reset()
{
    if (this->enabled())
    {
        states_.radius[tid_] = 0;
    }
}

//---------------------------------------------------------------------------//
/*!
 * Radius of the cached sphere (zero if invalid or disabled).
 */
CELER_FUNCTION real_type SafetySphereView::radius() const
{
    return this->enabled() ? states_.radius[tid_] : 0;
}

//---------------------------------------------------------------------------//
/*!
 * Safety search distance factor for a refresh (zero if not allowed).
 */
CELER_FUNCTION real_type SafetySphereView::refresh_factor() const
{
    return (allow_refresh_ && this->enabled()) ? states_.refresh_factor : 0;
}

//---------------------------------------------------------------------------//
/*!
 * Whether computing a new sphere at \c pos is worthwhile.
 *
 * This is true if refreshing is allowed and there is no valid sphere, or if
 * \c pos has moved more than half a radius from the center: closer to the
 * center, a new safety is unlikely to be much larger than the remaining part
 * of the cached sphere. With \c refresh_roomy , a refresh also requires the
 * previous sphere to be at least as large as the query distance \c dist , so
 * that tracks in thin regions (where any new sphere is also small) do not
 * pay for useless safety queries.
 */
CELER_FUNCTION bool SafetySphereView::should_refresh(Real3 const& pos,
                                                     real_type dist) const
{
    if (!(this->refresh_factor() > 0))
    {
        return false;
    }
    real_type const r = states_.radius[tid_];
    if (states_.refresh_roomy)
    {
        // Only refresh where the previous sphere could hold this query
        if (r < dist)
        {
            return false;
        }
    }
    else if (r == 0)
    {
        return true;
    }
    Real3 const delta = pos - states_.center[tid_];
    return 4 * dot_product(delta, delta) > r * r;
}

//---------------------------------------------------------------------------//
}  // namespace celeritas
