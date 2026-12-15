//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/SafetySphere.test.cc
//---------------------------------------------------------------------------//
#include "corecel/data/StateDataStore.hh"
#include "corecel/math/ArrayUtils.hh"
#include "geocel/Types.hh"
#include "celeritas/geo/SafetySphereData.hh"
#include "celeritas/geo/SafetySphereGeoTrackView.hh"
#include "celeritas/geo/SafetySphereView.hh"

#include "celeritas_test.hh"

namespace celeritas
{
namespace test
{
//---------------------------------------------------------------------------//
/*!
 * Track view inside a single sphere of radius R about the origin.
 *
 * It counts the geometry queries it answers.
 */
class MockSphereTrackView
{
  public:
    using Initializer_t = GeoTrackInitializer;
    using real_type = ::celeritas::real_type;

    struct Counts
    {
        int next_step{0};
        int safety{0};
    };

    MockSphereTrackView(real_type radius, Counts* counts)
        : radius_{radius}, counts_{counts}
    {
    }

    MockSphereTrackView& operator=(Initializer_t const& init)
    {
        pos_ = init.pos;
        dir_ = init.dir;
        on_boundary_ = false;
        return *this;
    }

    Real3 const& pos() const { return pos_; }
    Real3 const& dir() const { return dir_; }
    bool is_on_boundary() const { return on_boundary_; }

    Propagation find_next_step(real_type max_step)
    {
        ++counts_->next_step;
        // Distance to the sphere along dir: solve |p + t d| = R
        real_type b = dot_product(pos_, dir_);
        real_type c = dot_product(pos_, pos_) - radius_ * radius_;
        real_type t = -b + std::sqrt(b * b - c);
        Propagation result;
        result.boundary = t <= max_step;
        result.distance = result.boundary ? t : max_step;
        next_step_ = result.distance;
        return result;
    }
    real_type find_safety(real_type max_safety)
    {
        ++counts_->safety;
        return std::fmin(radius_ - norm(pos_), max_safety);
    }
    real_type find_safety()
    {
        return this->find_safety(std::numeric_limits<real_type>::infinity());
    }
    void move_internal(real_type step)
    {
        // Mimics a real view: requires a preceding find_next_step
        CELER_VALIDATE(step <= next_step_, << "no next step");
        axpy(step, dir_, &pos_);
        next_step_ -= step;
    }
    void move_internal(Real3 const& pos)
    {
        pos_ = pos;
        next_step_ = 0;
    }
    void set_dir(Real3 const& dir) { dir_ = dir; }
    void cross_boundary() { on_boundary_ = true; }

  private:
    real_type radius_;
    Counts* counts_;
    Real3 pos_{0, 0, 0};
    Real3 dir_{1, 0, 0};
    real_type next_step_{0};
    bool on_boundary_{false};
};

//---------------------------------------------------------------------------//
class SafetySphereTest : public ::celeritas::test::Test
{
  protected:
    using StateStore = StateDataStore<SafetySphereStateData, MemSpace::host>;
    using GeoView = SafetySphereGeoTrackView<MockSphereTrackView>;

    void SetUp() override { store_ = StateStore{1}; }

    SafetySphereView sphere() { return {store_.ref(), TrackSlotId{0}}; }

    GeoView make_geo(real_type radius)
    {
        return GeoView{this->sphere(), radius, &counts_};
    }

    StateStore store_;
    MockSphereTrackView::Counts counts_;
};

TEST_F(SafetySphereTest, view)
{
    auto sphere = this->sphere();
    EXPECT_TRUE(sphere.enabled());
    EXPECT_EQ(0, sphere.radius());
    EXPECT_FALSE(sphere.contains({0, 0, 0}, 0));

    sphere.update({1, 0, 0}, 2);
    EXPECT_EQ(2, sphere.radius());
    EXPECT_TRUE(sphere.contains({1, 0, 0}, 1.5));
    EXPECT_TRUE(sphere.contains({2, 0, 0}, 0.5));
    EXPECT_FALSE(sphere.contains({2, 0, 0}, 1.5));
    EXPECT_FALSE(sphere.contains({1, 0, 0}, 2));

    sphere.reset();
    EXPECT_FALSE(sphere.contains({1, 0, 0}, 0.1));
}

TEST_F(SafetySphereTest, disabled)
{
    SafetySphereStateData<Ownership::reference, MemSpace::host> empty;
    SafetySphereView sphere{empty, TrackSlotId{0}};
    EXPECT_FALSE(sphere.enabled());
    sphere.update({0, 0, 0}, 10);
    EXPECT_EQ(0, sphere.radius());
    EXPECT_FALSE(sphere.contains({0, 0, 0}, 1));
}

TEST_F(SafetySphereTest, safety)
{
    auto geo = this->make_geo(10);
    geo = GeoTrackInitializer{{0, 0, 0}, {1, 0, 0}};

    // First query is computed and cached
    EXPECT_EQ(4, geo.find_safety(4));
    EXPECT_EQ(1, counts_.safety);
    EXPECT_EQ(4, geo.safety_sphere().radius());

    // Smaller query at the same point is answered from the cache
    EXPECT_EQ(3, geo.find_safety(3));
    EXPECT_EQ(1, counts_.safety);

    // Move within the sphere: cached only if the ball fits
    geo.move_internal(Real3{1, 0, 0});
    EXPECT_EQ(3, geo.find_safety(3));
    EXPECT_EQ(1, counts_.safety);
    EXPECT_EQ(5, geo.find_safety(5));
    EXPECT_EQ(2, counts_.safety);
    EXPECT_EQ(5, geo.safety_sphere().radius());

    // Unlimited query always recomputes
    EXPECT_EQ(9, geo.find_safety());
    EXPECT_EQ(3, counts_.safety);
    EXPECT_EQ(9, geo.safety_sphere().radius());
}

TEST_F(SafetySphereTest, next_step)
{
    auto geo = this->make_geo(10);
    geo = GeoTrackInitializer{{0, 0, 0}, {1, 0, 0}};

    // No sphere yet: query the geometry
    auto prop = geo.find_next_step(2);
    EXPECT_EQ(2, prop.distance);
    EXPECT_FALSE(prop.boundary);
    EXPECT_EQ(1, counts_.next_step);
    geo.move_internal(real_type{2});

    // Seed the sphere at x=2 with radius 8
    EXPECT_EQ(8, geo.find_safety(100));
    for (int i = 0; i < 3; ++i)
    {
        // Skipped: the segment stays within the sphere
        prop = geo.find_next_step(2);
        EXPECT_EQ(2, prop.distance);
        EXPECT_FALSE(prop.boundary);
        geo.move_internal(real_type{2});
    }
    EXPECT_EQ(1, counts_.next_step);
    EXPECT_VEC_SOFT_EQ((Real3{8, 0, 0}), geo.pos());

    // Segment would leave the sphere: geometry finds the boundary
    prop = geo.find_next_step(5);
    EXPECT_EQ(2, counts_.next_step);
    EXPECT_TRUE(prop.boundary);
    EXPECT_SOFT_EQ(2, prop.distance);

    // Crossing invalidates the sphere
    geo.cross_boundary();
    EXPECT_EQ(0, geo.safety_sphere().radius());
}

TEST_F(SafetySphereTest, refresh)
{
    store_.ref().refresh_factor = 2;
    GeoView geo{SafetySphereView{store_.ref(), TrackSlotId{0}, true},
                real_type{10},
                &counts_};
    geo = GeoTrackInitializer{{0, 0, 0}, {1, 0, 0}};

    // No sphere: one safety query (up to 2 * 2) replaces the distance query
    auto prop = geo.find_next_step(2);
    EXPECT_EQ(2, prop.distance);
    EXPECT_FALSE(prop.boundary);
    EXPECT_EQ(0, counts_.next_step);
    EXPECT_EQ(1, counts_.safety);
    EXPECT_EQ(4, geo.safety_sphere().radius());
    geo.move_internal(real_type{2});

    // At x=2 (half a radius from the center), 3 is not covered but a refresh
    // is not worthwhile: query the geometry
    prop = geo.find_next_step(3);
    EXPECT_FALSE(prop.boundary);
    EXPECT_EQ(1, counts_.next_step);
    EXPECT_EQ(1, counts_.safety);
    geo.move_internal(real_type{2});

    // At x=4: refresh (up to 2 * 2) gives a new sphere of radius 4 there
    prop = geo.find_next_step(2);
    EXPECT_FALSE(prop.boundary);
    EXPECT_EQ(1, counts_.next_step);
    EXPECT_EQ(2, counts_.safety);
    geo.move_internal(real_type{2});

    // At x=6, 5 is not covered and no refresh: the geometry finds the
    // boundary
    prop = geo.find_next_step(5);
    EXPECT_EQ(2, counts_.next_step);
    EXPECT_EQ(2, counts_.safety);
    EXPECT_TRUE(prop.boundary);
    EXPECT_SOFT_EQ(4, prop.distance);
}

TEST_F(SafetySphereTest, refresh_roomy)
{
    store_.ref().refresh_factor = 2;
    store_.ref().refresh_roomy = true;
    GeoView geo{SafetySphereView{store_.ref(), TrackSlotId{0}, true},
                real_type{10},
                &counts_};
    geo = GeoTrackInitializer{{0, 0, 0}, {1, 0, 0}};

    // No previous sphere: not roomy, so no refresh
    geo.find_next_step(2);
    EXPECT_EQ(1, counts_.next_step);
    EXPECT_EQ(0, counts_.safety);
    geo.move_internal(real_type{2});

    // Previous sphere of radius 3 at x=2
    EXPECT_EQ(3, geo.find_safety(3));
    EXPECT_EQ(1, counts_.safety);
    geo.move_internal(Real3{4, 0, 0});

    // Moved by 2 > r/2 and r=3 >= 2.5: refresh (up to 5) covers the query
    auto prop = geo.find_next_step(2.5);
    EXPECT_FALSE(prop.boundary);
    EXPECT_EQ(1, counts_.next_step);
    EXPECT_EQ(2, counts_.safety);
    EXPECT_EQ(5, geo.safety_sphere().radius());

    // Query larger than the previous sphere (r=5): no refresh
    geo.move_internal(Real3{7, 0, 0});
    geo.find_next_step(6);
    EXPECT_EQ(2, counts_.next_step);
    EXPECT_EQ(2, counts_.safety);
}

TEST_F(SafetySphereTest, no_refresh_if_not_allowed)
{
    store_.ref().refresh_factor = 2;
    auto geo = this->make_geo(10);
    geo = GeoTrackInitializer{{0, 0, 0}, {1, 0, 0}};
    geo.find_next_step(2);
    EXPECT_EQ(1, counts_.next_step);
    EXPECT_EQ(0, counts_.safety);
}

TEST_F(SafetySphereTest, initialize_resets)
{
    auto geo = this->make_geo(10);
    geo = GeoTrackInitializer{{0, 0, 0}, {1, 0, 0}};
    geo.find_safety(5);
    EXPECT_EQ(5, geo.safety_sphere().radius());
    geo = GeoTrackInitializer{{1, 0, 0}, {0, 1, 0}};
    EXPECT_EQ(0, geo.safety_sphere().radius());
}

//---------------------------------------------------------------------------//
}  // namespace test
}  // namespace celeritas
