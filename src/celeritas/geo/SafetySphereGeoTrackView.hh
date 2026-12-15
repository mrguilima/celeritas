//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/SafetySphereGeoTrackView.hh
//! \sa test/celeritas/geo/SafetySphere.test.cc
//---------------------------------------------------------------------------//
#pragma once

#include <utility>

#include "corecel/Macros.hh"
#include "corecel/math/ArrayUtils.hh"
#include "geocel/Types.hh"

#include "SafetySphereView.hh"

namespace celeritas
{
//---------------------------------------------------------------------------//
/*!
 * Answer geometry queries from a cached safety sphere when possible.
 *
 * This wrapper derives from a geometry track view and keeps the track's
 * safety sphere (see \c SafetySphereView ) up to date. A query is answered
 * without calling the underlying geometry only when the sphere proves that the
 * underlying geometry would return exactly the same result:
 * - \c find_safety(max) returns \c max if the ball of radius \c max about the
 *   current position is inside the sphere, since the geometry clamps the
 *   safety to the requested maximum. Otherwise the geometry is queried and
 *   the result is cached as the new sphere centered at the current position.
 * - \c find_next_step(max) returns <code>{max, boundary=false}</code> if the
 *   segment of length \c max from the current position is inside the
 *   sphere. Since the field propagator searches along each chord up to the
 *   chord length plus a small tolerance, a substep is accepted without a
 *   geometry call exactly when the whole chord (and hence, to within the
 *   driver's chord tolerance, the curved substep) lies inside the sphere.
 *
 * If refreshing is allowed (see \c SafetySphereView::should_refresh ), a
 * distance query that the sphere does not cover is preceded by a safety query
 * searching up to \c refresh_factor times the query distance, and is skipped
 * if the new sphere covers it. Results are unchanged; only the mix of queries
 * changes.
 *
 * The sphere is a purely geometric statement about the current volume, so it
 * remains valid under any movement and direction change \em within the
 * volume. It is invalidated on initialization and boundary crossing.
 *
 * After a skipped \c find_next_step, a subsequent linear \c move_internal is
 * applied as a move to the explicit end position, because the underlying view
 * has no "next step" state.
 */
template<class GTV>
class SafetySphereGeoTrackView : public GTV
{
  public:
    //!@{
    //! \name Type aliases
    using Base = GTV;
    using Initializer_t = typename GTV::Initializer_t;
    using real_type = typename GTV::real_type;
    //!@}

  public:
    // Construct with a safety sphere view and the base view arguments
    template<class... Args>
    inline CELER_FUNCTION SafetySphereGeoTrackView(SafetySphereView sphere,
                                                   Args&&... args);

    // Initialize the state
    inline CELER_FUNCTION SafetySphereGeoTrackView& operator=(
        Initializer_t const& init);

    // Find the distance to the next boundary, up to a maximum
    inline CELER_FUNCTION Propagation find_next_step(real_type max_step);

    // Find the safety distance, up to a maximum
    inline CELER_FUNCTION real_type find_safety(real_type max_safety);

    // Find the safety distance (unlimited)
    inline CELER_FUNCTION real_type find_safety();

    // Move a distance along the current direction
    inline CELER_FUNCTION void move_internal(real_type step);

    //! Move within the current volume to a nearby point
    CELER_FUNCTION void move_internal(Real3 const& pos)
    {
        skipped_next_step_ = false;
        Base::move_internal(pos);
    }

    // Cross from one side of the current surface to the other
    inline CELER_FUNCTION void cross_boundary();

    //! Access the safety sphere
    CELER_FUNCTION SafetySphereView const& safety_sphere() const
    {
        return sphere_;
    }

  private:
    SafetySphereView sphere_;
    bool skipped_next_step_{false};
};

//---------------------------------------------------------------------------//
// INLINE DEFINITIONS
//---------------------------------------------------------------------------//
/*!
 * Construct with a safety sphere view and the base view arguments.
 */
template<class GTV>
template<class... Args>
CELER_FUNCTION SafetySphereGeoTrackView<GTV>::SafetySphereGeoTrackView(
    SafetySphereView sphere, Args&&... args)
    : Base(std::forward<Args>(args)...), sphere_{sphere}
{
}

//---------------------------------------------------------------------------//
/*!
 * Initialize the state and invalidate the sphere.
 */
template<class GTV>
CELER_FUNCTION auto SafetySphereGeoTrackView<GTV>::operator=(
    Initializer_t const& init) -> SafetySphereGeoTrackView&
{
    sphere_.reset();
    skipped_next_step_ = false;
    Base::operator=(init);
    return *this;
}

//---------------------------------------------------------------------------//
/*!
 * Find the distance to the next boundary, up to a maximum.
 */
template<class GTV>
CELER_FUNCTION Propagation SafetySphereGeoTrackView<GTV>::find_next_step(
    real_type max_step)
{
    if (!this->is_on_boundary())
    {
        bool covered = sphere_.contains(this->pos(), max_step);
        if (!covered && sphere_.should_refresh(this->pos(), max_step))
        {
            // Compute a new sphere: one safety query that may replace this
            // and later distance queries
            real_type const factor = sphere_.refresh_factor();
            real_type const limit
                = factor * max_step > max_step ? factor * max_step : max_step;
            real_type safety = Base::find_safety(limit);
            sphere_.update(this->pos(), safety);
            covered = sphere_.contains(this->pos(), max_step);
        }
        if (covered)
        {
            // No boundary within max_step: the geometry would return exactly
            // this
            skipped_next_step_ = true;
            Propagation result;
            result.distance = max_step;
            result.boundary = false;
            return result;
        }
    }
    skipped_next_step_ = false;
    return Base::find_next_step(max_step);
}

//---------------------------------------------------------------------------//
/*!
 * Find the safety distance, up to a maximum.
 */
template<class GTV>
CELER_FUNCTION auto SafetySphereGeoTrackView<GTV>::find_safety(
    real_type max_safety) -> real_type
{
    if (sphere_.contains(this->pos(), max_safety))
    {
        // The true safety is at least max_safety, which the geometry would
        // return after clamping
        return max_safety;
    }
    real_type safety = Base::find_safety(max_safety);
    sphere_.update(this->pos(), safety);
    return safety;
}

//---------------------------------------------------------------------------//
/*!
 * Find the safety distance (unlimited).
 */
template<class GTV>
CELER_FUNCTION auto SafetySphereGeoTrackView<GTV>::find_safety() -> real_type
{
    real_type safety = Base::find_safety();
    sphere_.update(this->pos(), safety);
    return safety;
}

//---------------------------------------------------------------------------//
/*!
 * Move a distance along the current direction.
 */
template<class GTV>
CELER_FUNCTION void SafetySphereGeoTrackView<GTV>::move_internal(real_type step)
{
    if (skipped_next_step_)
    {
        // The base view has no "next step": move to the explicit position
        skipped_next_step_ = false;
        Real3 pos = this->pos();
        axpy(step, this->dir(), &pos);
        Base::move_internal(pos);
        return;
    }
    Base::move_internal(step);
}

//---------------------------------------------------------------------------//
/*!
 * Cross a boundary, invalidating the sphere.
 */
template<class GTV>
CELER_FUNCTION void SafetySphereGeoTrackView<GTV>::cross_boundary()
{
    sphere_.reset();
    skipped_next_step_ = false;
    Base::cross_boundary();
}

//---------------------------------------------------------------------------//
}  // namespace celeritas
