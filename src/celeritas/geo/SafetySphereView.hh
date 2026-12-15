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
    inline CELER_FUNCTION SafetySphereView(StateRef const& states,
                                           TrackSlotId tid);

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

  private:
    StateRef const& states_;
    TrackSlotId tid_;
};

//---------------------------------------------------------------------------//
// INLINE DEFINITIONS
//---------------------------------------------------------------------------//
/*!
 * Construct from state data and track slot.
 */
CELER_FUNCTION SafetySphereView::SafetySphereView(StateRef const& states,
                                                  TrackSlotId tid)
    : states_(states), tid_(tid)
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
}  // namespace celeritas
