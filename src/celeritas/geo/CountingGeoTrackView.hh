//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/CountingGeoTrackView.hh
//! \sa test/celeritas/geo/GeoCallCounters.test.cc
//---------------------------------------------------------------------------//
#pragma once

#include <utility>
#if !CELER_DEVICE_COMPILE
#    include <optional>
#endif

#include "corecel/Macros.hh"
#include "geocel/Types.hh"

#include "GeoCallCounters.hh"

namespace celeritas
{
//---------------------------------------------------------------------------//
/*!
 * Count geometry operations performed through a geometry track view.
 *
 * This diagnostic wrapper \em derives from the underlying track view so that
 * every accessor and operation not listed here is inherited unchanged. The
 * mutating/searching operations are shadowed: each increments a global host
 * counter (see \c count_geo_call) for the track's category and then forwards
 * to the base class.
 *
 * Counting is \em host only: when compiled for a device the wrapper forwards
 * without counting. If \c geo_call_detail_enabled , the queries
 * (\c find_next_step, \c find_safety, \c cross_boundary ) are also recorded
 * per volume and per energy bin (see \c count_energy ). It is enabled in the
 * core stepping loop by the
 * \c CELERITAS_GEO_COUNTERS configuration option.
 *
 * \note Since the shadowed functions are not virtual, a call is counted only
 * when made through this type (not through a reference to the base class).
 */
template<class GTV>
class CountingGeoTrackView : public GTV
{
  public:
    //!@{
    //! \name Type aliases
    using Base = GTV;
    using Initializer_t = typename GTV::Initializer_t;
    //!@}

  public:
    // Construct with a counting category and the base view arguments
    template<class... Args>
    inline CELER_FUNCTION CountingGeoTrackView(GeoCallCategory cat,
                                               Args&&... args);

    // Initialize the state
    inline CELER_FUNCTION CountingGeoTrackView& operator=(
        Initializer_t const& init);

    //! Find the distance to the next boundary
    template<class... Args>
    CELER_FUNCTION decltype(auto) find_next_step(Args&&... args)
    {
        this->count(GeoCall::find_next_step);
        [[maybe_unused]] auto detail = this->detail(GeoCall::find_next_step);
        return Base::find_next_step(std::forward<Args>(args)...);
    }

    //! Find the safety distance
    template<class... Args>
    CELER_FUNCTION decltype(auto) find_safety(Args&&... args)
    {
        this->count(GeoCall::find_safety);
        [[maybe_unused]] auto detail = this->detail(GeoCall::find_safety);
        return Base::find_safety(std::forward<Args>(args)...);
    }

    //! Move within the current volume
    template<class T>
    CELER_FUNCTION void move_internal(T const& step_or_pos)
    {
        this->count(GeoCall::move_internal);
        Base::move_internal(step_or_pos);
    }

    //! Move to the boundary in preparation for crossing it
    CELER_FUNCTION void move_to_boundary()
    {
        this->count(GeoCall::move_to_boundary);
        Base::move_to_boundary();
    }

    //! Cross from one side of the current surface to the other
    CELER_FUNCTION void cross_boundary()
    {
        this->count(GeoCall::cross_boundary);
        [[maybe_unused]] auto detail = this->detail(GeoCall::cross_boundary);
        Base::cross_boundary();
    }

    //! Change the direction
    template<class T>
    CELER_FUNCTION void set_dir(T const& dir)
    {
        this->count(GeoCall::set_dir);
        Base::set_dir(dir);
    }

    //! Set the track energy used to bin detailed counts [MeV]
    CELER_FUNCTION void count_energy(real_type energy_mev)
    {
        energy_ = energy_mev;
    }

  private:
#if !CELER_DEVICE_COMPILE
    using DetailScope = std::optional<GeoCallDetailScope>;
#else
    struct DetailScope
    {
    };
#endif

    GeoCallCategory cat_;
    real_type energy_{0};

    //! Start recording a query in the detailed tables (host only, if enabled)
    CELER_FUNCTION DetailScope detail([[maybe_unused]] GeoCall call) const
    {
#if !CELER_DEVICE_COMPILE
        if (geo_call_detail_enabled())
        {
            return DetailScope{
                std::in_place, cat_, call, Base::volume_id(), energy_};
        }
#endif
        return {};
    }

    //! Increment the global counter (host only)
    CELER_FORCEINLINE_FUNCTION void count([[maybe_unused]] GeoCall call) const
    {
#if !CELER_DEVICE_COMPILE
        count_geo_call(cat_, call);
#endif
    }
};

//---------------------------------------------------------------------------//
// INLINE DEFINITIONS
//---------------------------------------------------------------------------//
/*!
 * Construct with a counting category and the base view arguments.
 */
template<class GTV>
template<class... Args>
CELER_FUNCTION CountingGeoTrackView<GTV>::CountingGeoTrackView(
    GeoCallCategory cat, Args&&... args)
    : Base(std::forward<Args>(args)...), cat_{cat}
{
}

//---------------------------------------------------------------------------//
/*!
 * Initialize the state.
 */
template<class GTV>
CELER_FUNCTION auto CountingGeoTrackView<GTV>::operator=(
    Initializer_t const& init) -> CountingGeoTrackView&
{
    this->count(GeoCall::initialize);
    Base::operator=(init);
    return *this;
}

//---------------------------------------------------------------------------//
}  // namespace celeritas
