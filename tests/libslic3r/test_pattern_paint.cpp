#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

#include "libslic3r/Model.hpp"
#include "libslic3r/PatternPaint.hpp"
#include "libslic3r/TriangleMesh.hpp"
#include "libslic3r/TriangleSelector.hpp"

using namespace Slic3r;

namespace {

ModelObject *add_cube(Model &model)
{
    ModelObject *object = model.add_object();
    object->add_volume(TriangleMesh(its_make_cube(20., 20., 20.)));
    object->add_instance();
    return object;
}

double area(const indexed_triangle_set &its)
{
    double sum = 0.;
    for (const stl_triangle_vertex_indices &f : its.indices)
        sum += 0.5 * (its.vertices[f[1]] - its.vertices[f[0]]).cast<double>().cross((its.vertices[f[2]] - its.vertices[f[0]]).cast<double>()).norm();
    return sum;
}

indexed_triangle_set painted(const ModelObject &object, unsigned int filament)
{
    const ModelVolume &volume = *object.volumes.front();
    return volume.mmu_segmentation_facets.get_facets_strict(volume, EnforcerBlockerType(int(EnforcerBlockerType::Extruder1) + int(filament) - 1));
}

} // namespace

TEST_CASE("Stripes paint each band of the cube with its own filament", "[PatternPaint]")
{
    Model        model;
    ModelObject *cube = add_cube(model);
    PatternPaint::Settings settings;
    settings.pattern   = PatternPaint::find("stripes");
    settings.size      = 5.;
    settings.filaments = {1, 2, 3};
    REQUIRE(settings.pattern >= 0);
    const double detail = PatternPaint::paint(*cube, settings);
    CHECK(detail == 0.4);
    // Bands 5 mm high: filament 2 from 5 to 10 mm, filament 3 from 10 to 15 mm.
    for (unsigned int filament : {2u, 3u}) {
        const indexed_triangle_set its = painted(*cube, filament);
        REQUIRE(!its.indices.empty());
        float low = 1e9f, high = -1e9f;
        for (const stl_triangle_vertex_indices &f : its.indices)
            for (int k = 0; k < 3; ++k) {
                const float z = (cube->volumes.front()->get_matrix().cast<float>() * its.vertices[f[k]]).z();
                low           = std::min(low, z);
                high          = std::max(high, z);
            }
        INFO("filament " << filament << ": " << low << " to " << high);
        CHECK(low >= 5.f * (filament - 1) - 0.5f);
        CHECK(high <= 5.f * filament + 0.5f);
    }
    // All of the surface is painted.
    double total = 0.;
    for (unsigned int filament : {1u, 2u, 3u})
        total += area(painted(*cube, filament));
    CHECK(std::abs(total - 6. * 400.) < 1.);
}

TEST_CASE("A big object is painted more coarsely, within the budget", "[PatternPaint]")
{
    Model        model;
    ModelObject *cube = add_cube(model);
    cube->instances.front()->set_scaling_factor(Vec3d::Constant(10.));
    PatternPaint::Settings settings;
    settings.pattern   = PatternPaint::find("camo");
    settings.filaments = {1, 2, 3, 4};
    settings.budget    = 200000;
    CHECK(PatternPaint::paint(*cube, settings) > 0.4);
}

TEST_CASE("Every pattern uses each of its colours", "[PatternPaint]")
{
    const std::vector<PatternPaint::Pattern> &list = PatternPaint::patterns();
    const Vec3d low(0., 0., 0.), high(60., 60., 60.);
    for (int i = 0; i < int(list.size()); ++i) {
        std::vector<int> counts(list[i].colours.size(), 0);
        int              n = 0;
        for (int x = 0; x < 40; ++x)
            for (int y = 0; y < 40; ++y)
                for (int z = 0; z < 40; ++z, ++n)
                    ++counts[PatternPaint::sample(i, Vec3d(x * 1.5 + 0.3, y * 1.5 + 0.7, z * 1.5 + 0.1), 10., 7, low, high)];
        std::string shares;
        for (int c : counts)
            shares += std::to_string(100 * c / n) + "% ";
        INFO(list[i].id << ": " << shares);
        for (int c : counts)
            CHECK(c > n / 300);
    }
}

