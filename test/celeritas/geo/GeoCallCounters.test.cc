//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/geo/GeoCallCounters.test.cc
//---------------------------------------------------------------------------//
#include "celeritas/geo/GeoCallCounters.hh"

#include "corecel/io/JsonPimpl.hh"
#include "geocel/Types.hh"
#include "celeritas/geo/CountingGeoTrackView.hh"

#include "celeritas_test.hh"

namespace celeritas
{
namespace test
{
//---------------------------------------------------------------------------//
//! Minimal stand-in for a geometry track view
class MockGeoTrackView
{
  public:
    using Initializer_t = GeoTrackInitializer;

    explicit MockGeoTrackView(int* uncounted) : uncounted_{uncounted} {}

    MockGeoTrackView& operator=(Initializer_t const& init)
    {
        pos_ = init.pos;
        return *this;
    }

    VolumeId volume_id() const { return VolumeId{0}; }

    Real3 const& pos() const
    {
        ++*uncounted_;
        return pos_;
    }

    Propagation find_next_step(real_type d) { return {d, false}; }
    real_type find_safety() { return 1; }
    real_type find_safety(real_type d) { return d; }
    void move_internal(real_type) {}
    void move_internal(Real3 const& pos) { pos_ = pos; }
    void move_to_boundary() {}
    void cross_boundary() {}
    void set_dir(Real3 const&) {}

  private:
    int* uncounted_;
    Real3 pos_{0, 0, 0};
};

//---------------------------------------------------------------------------//
class GeoCallCountersTest : public ::celeritas::test::Test
{
  protected:
    void SetUp() override { reset_geo_call_counts(); }
    void TearDown() override { reset_geo_call_counts(); }
};

TEST_F(GeoCallCountersTest, strings)
{
    EXPECT_STREQ("find_next_step", to_cstring(GeoCall::find_next_step));
    EXPECT_STREQ("neutral", to_cstring(GeoCallCategory::neutral));
}

TEST_F(GeoCallCountersTest, counting)
{
    int uncounted = 0;
    {
        CountingGeoTrackView<MockGeoTrackView> geo{GeoCallCategory::charged,
                                                   &uncounted};
        geo = GeoTrackInitializer{{1, 2, 3}, {1, 0, 0}};
        auto prop = geo.find_next_step(real_type{2.5});
        EXPECT_REAL_EQ(2.5, prop.distance);
        EXPECT_REAL_EQ(1, geo.find_safety());
        EXPECT_REAL_EQ(0.5, geo.find_safety(real_type{0.5}));
        geo.move_internal(real_type{0.1});
        geo.move_internal(Real3{4, 5, 6});
        geo.set_dir(Real3{0, 1, 0});
        geo.move_to_boundary();
        geo.cross_boundary();
        EXPECT_VEC_EQ((Real3{4, 5, 6}), geo.pos());
    }
    {
        CountingGeoTrackView<MockGeoTrackView> geo{GeoCallCategory::neutral,
                                                   &uncounted};
        geo.find_next_step(real_type{1});
        geo.find_next_step(real_type{1});
    }
    // Accessors are inherited and not counted
    EXPECT_EQ(1, uncounted);

    auto counts = get_geo_call_counts();
    auto const& c = counts[GeoCallCategory::charged];
    EXPECT_EQ(1, c[GeoCall::initialize]);
    EXPECT_EQ(1, c[GeoCall::find_next_step]);
    EXPECT_EQ(2, c[GeoCall::find_safety]);
    EXPECT_EQ(2, c[GeoCall::move_internal]);
    EXPECT_EQ(1, c[GeoCall::move_to_boundary]);
    EXPECT_EQ(1, c[GeoCall::cross_boundary]);
    EXPECT_EQ(1, c[GeoCall::set_dir]);
    EXPECT_EQ(2, counts[GeoCallCategory::neutral][GeoCall::find_next_step]);
    EXPECT_EQ(0, counts[GeoCallCategory::optical][GeoCall::find_next_step]);

    reset_geo_call_counts();
    EXPECT_EQ(
        0,
        get_geo_call_counts()[GeoCallCategory::charged][GeoCall::find_safety]);
}

TEST_F(GeoCallCountersTest, energy_bins)
{
    EXPECT_EQ(0, geo_call_energy_bin(0));
    EXPECT_EQ(0, geo_call_energy_bin(0.05));
    EXPECT_EQ(1, geo_call_energy_bin(0.1));
    EXPECT_EQ(2, geo_call_energy_bin(5));
    EXPECT_EQ(4, geo_call_energy_bin(999));
    EXPECT_EQ(5, geo_call_energy_bin(1000));
    EXPECT_EQ(5, geo_call_energy_bin(1e6));
}

TEST_F(GeoCallCountersTest, output)
{
    count_geo_call(GeoCallCategory::neutral, GeoCall::cross_boundary);
    GeoCallCountersOutput out;
    EXPECT_EQ("geo-counters", out.label());
    std::string s = to_string(out);
    EXPECT_NE(std::string::npos, s.find(R"("cross_boundary":1)")) << s;
}

//---------------------------------------------------------------------------//
}  // namespace test
}  // namespace celeritas
