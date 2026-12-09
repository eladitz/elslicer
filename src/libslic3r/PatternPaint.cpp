#include "PatternPaint.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

#include "Model.hpp"
#include "TriangleSelector.hpp"

namespace Slic3r {
namespace PatternPaint {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// Noise
// ---------------------------------------------------------------------------------------------------------------

uint32_t hash(int x, int y, int z, uint32_t seed)
{
    uint32_t h = seed * 0x9E3779B1u ^ uint32_t(x) * 0x85EBCA77u ^ uint32_t(y) * 0xC2B2AE3Du ^ uint32_t(z) * 0x27D4EB2Fu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

double unit(uint32_t h) { return double(h & 0xFFFFFF) / double(0x1000000); }

double fade(double t) { return t * t * t * (t * (t * 6. - 15.) + 10.); }

double grad(uint32_t h, double x, double y, double z)
{
    // The twelve edges of a cube.
    switch (h % 12) {
    case 0: return x + y;
    case 1: return -x + y;
    case 2: return x - y;
    case 3: return -x - y;
    case 4: return x + z;
    case 5: return -x + z;
    case 6: return x - z;
    case 7: return -x - z;
    case 8: return y + z;
    case 9: return -y + z;
    case 10: return y - z;
    default: return -y - z;
    }
}

// Gradient noise, about -1..1.
double noise(const Vec3d &p, uint32_t seed)
{
    const double fx = std::floor(p.x()), fy = std::floor(p.y()), fz = std::floor(p.z());
    const int    x = int(fx), y = int(fy), z = int(fz);
    const double dx = p.x() - fx, dy = p.y() - fy, dz = p.z() - fz;
    const double u = fade(dx), v = fade(dy), w = fade(dz);
    auto g = [&](int i, int j, int k) { return grad(hash(x + i, y + j, z + k, seed), dx - i, dy - j, dz - k); };
    auto lerp = [](double a, double b, double t) { return a + (b - a) * t; };
    return lerp(lerp(lerp(g(0, 0, 0), g(1, 0, 0), u), lerp(g(0, 1, 0), g(1, 1, 0), u), v),
                lerp(lerp(g(0, 0, 1), g(1, 0, 1), u), lerp(g(0, 1, 1), g(1, 1, 1), u), v), w);
}

// Several octaves of noise, scaled back to about -1..1.
double fbm(const Vec3d &p, uint32_t seed, int octaves = 4)
{
    double sum = 0., amp = 1., norm = 0.;
    Vec3d  q   = p;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * noise(q, seed + 101 * i);
        norm += amp;
        amp *= 0.5;
        q = q * 2.03 + Vec3d(17.1, 3.7, 9.3);
    }
    return sum / norm * 1.6;
}

double turbulence(const Vec3d &p, uint32_t seed, int octaves = 4)
{
    double sum = 0., amp = 1., norm = 0.;
    Vec3d  q   = p;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * std::abs(noise(q, seed + 211 * i));
        norm += amp;
        amp *= 0.5;
        q *= 2.07;
    }
    return sum / norm;
}

Vec3d warp(const Vec3d &p, uint32_t seed, double amount)
{
    return p + amount * Vec3d(fbm(p, seed + 1, 3), fbm(p, seed + 2, 3), fbm(p, seed + 3, 3));
}

struct Cell
{
    double   f1, f2;
    uint32_t id;
    Vec3d    centre;
};

// The nearest and second nearest of points scattered one to each unit cube.
Cell voronoi(const Vec3d &p, uint32_t seed, double jitter = 1.)
{
    const int x = int(std::floor(p.x())), y = int(std::floor(p.y())), z = int(std::floor(p.z()));
    Cell      c{1e9, 1e9, 0, Vec3d::Zero()};
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j)
            for (int k = -1; k <= 1; ++k) {
                const uint32_t h  = hash(x + i, y + j, z + k, seed);
                const Vec3d    at = Vec3d(x + i + 0.5 + jitter * (unit(h) - 0.5), y + j + 0.5 + jitter * (unit(h * 747796405u + 1) - 0.5),
                                          z + k + 0.5 + jitter * (unit(h * 2891336453u + 7) - 0.5));
                const double d = (at - p).norm();
                if (d < c.f1) {
                    c.f2     = c.f1;
                    c.f1     = d;
                    c.id     = h;
                    c.centre = at;
                } else if (d < c.f2)
                    c.f2 = d;
            }
    return c;
}

double frac(double v) { return v - std::floor(v); }

// Splits -1..1 into n about equal levels.
int levels(double v, int n)
{
    const double t = 0.5 + 0.5 * std::tanh(v * 1.6);
    return std::clamp(int(t * n), 0, n - 1);
}

struct Ctx
{
    Vec3d    p;    // in mm
    Vec3d    q;    // in pattern units
    uint32_t seed;
    Vec3d    low, high;
    // Height from the bottom of the object, 0..1.
    double height() const { return high.z() > low.z() ? std::clamp((p.z() - low.z()) / (high.z() - low.z()), 0., 1.) : 0.5; }
};

using Fn = int (*)(const Ctx &);

struct Def
{
    Pattern info;
    Fn      fn;
};

const std::vector<Def> &defs()
{
    static const std::vector<Def> list = {
        // --- Animals ------------------------------------------------------------------------------------------
        {{"rosettes", "Rosettes", "Animals", {"#d9a441", "#3b2412", "#8a5a22"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(warp(c.q, c.seed, 0.25), c.seed);
             const double broken = noise(c.q * 3.1, c.seed + 9);
             if (cell.f1 < 0.24) return 2;
             if (cell.f1 < 0.4 && broken > -0.25) return 1;
             return 0;
         }},
        {{"spots", "Spots", "Animals", {"#f2e6c9", "#2a2a2a"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(warp(c.q, c.seed, 0.3), c.seed);
             return cell.f1 < 0.26 + 0.14 * unit(cell.id) ? 1 : 0;
         }},
        {{"tiger", "Tiger stripes", "Animals", {"#e07a1f", "#1d1a17", "#f4ead8"}},
         [](const Ctx &c) {
             const double t = c.q.z() * 1.1 + 0.9 * fbm(c.q * 0.45, c.seed, 3);
             const double s = std::abs(frac(t) - 0.5) * 2.;
             const double width = 0.22 + 0.18 * fbm(c.q * 0.8, c.seed + 5, 2);
             if (s < width) return 1;
             return fbm(c.q * 0.35, c.seed + 8, 2) > 0.35 ? 2 : 0;
         }},
        {{"zebra", "Zebra", "Animals", {"#f4f1ea", "#151515"}},
         [](const Ctx &c) { return std::sin((c.q.z() * 1.4 + 0.7 * fbm(c.q * 0.4, c.seed, 3)) * PI * 2.) > 0. ? 1 : 0; }},
        {{"giraffe", "Patches", "Animals", {"#f1e2bd", "#b5651d", "#7a3e12"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(warp(c.q, c.seed, 0.18), c.seed);
             if (cell.f2 - cell.f1 < 0.11) return 0;
             return cell.id % 3 == 0 ? 2 : 1;
         }},
        {{"scales", "Scales", "Animals", {"#2f7d4a", "#a6d36b", "#123b22"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(c.q * 1.3, c.seed, 0.6);
             if (cell.f2 - cell.f1 < 0.07) return 2;
             return cell.f1 < 0.26 ? 1 : 0;
         }},
        {{"snake", "Snake bands", "Animals", {"#c8102e", "#111111", "#f3d23a"}},
         [](const Ctx &c) {
             const double t = frac(c.q.z() * 0.5 + 0.08 * noise(c.q * 2., c.seed));
             return t < 0.42 ? 0 : t < 0.5 ? 2 : t < 0.92 ? 1 : 2;
         }},
        {{"mottle", "Mottled", "Animals", {"#6b8f3a", "#3d5220", "#a9b86b"}},
         [](const Ctx &c) { return levels(fbm(c.q * 1.4, c.seed, 4), 3); }},
        // --- Camouflage ---------------------------------------------------------------------------------------
        {{"camo", "Woodland camo", "Camouflage", {"#556b2f", "#2e3b1f", "#8b6b3e", "#141414"}},
         [](const Ctx &c) { return levels(fbm(warp(c.q * 0.6, c.seed, 0.4), c.seed + 4, 4), 4); }},
        {{"desert", "Desert camo", "Camouflage", {"#d8c39a", "#b39060", "#7d6040"}},
         [](const Ctx &c) { return levels(fbm(warp(c.q * 0.5, c.seed, 0.5), c.seed + 4, 3), 3); }},
        {{"digital", "Digital camo", "Camouflage", {"#6f7f5a", "#3f4a32", "#9aa37b", "#22281b"}},
         [](const Ctx &c) {
             const Vec3d pixel(std::floor(c.q.x() * 6.), std::floor(c.q.y() * 6.), std::floor(c.q.z() * 6.));
             return levels(fbm(pixel / 6. * 0.6, c.seed + 4, 4), 4);
         }},
        {{"splinter", "Splinter", "Camouflage", {"#7d8a6a", "#4c5a3a", "#a59a74", "#2b2f24"}},
         [](const Ctx &c) {
             // Flat-sided shards: the nearest of a few planes through scattered points.
             const Cell cell = voronoi(Vec3d(c.q.x() * 0.6 + c.q.z() * 0.3, c.q.y() * 0.6 - c.q.z() * 0.2, c.q.z() * 0.25), c.seed, 1.);
             return int(cell.id % 4);
         }},
        // --- Stone and wood -----------------------------------------------------------------------------------
        {{"marble", "Marble", "Stone and wood", {"#efece6", "#b7b3ad", "#3a3a3a"}},
         [](const Ctx &c) {
             const double v = 0.5 + 0.5 * std::sin((c.q.x() * 0.6 + c.q.z() * 0.3 + 3.2 * turbulence(c.q * 0.5, c.seed)) * PI);
             return v > 0.94 ? 2 : v > 0.7 ? 1 : 0;
         }},
        {{"granite", "Granite", "Stone and wood", {"#9c9a97", "#4a4846", "#e2ddd6", "#1c1b1a"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(c.q * 4., c.seed, 1.);
             const double u = unit(cell.id);
             return u < 0.45 ? 0 : u < 0.75 ? 1 : u < 0.92 ? 2 : 3;
         }},
        {{"wood", "Wood grain", "Stone and wood", {"#c58b4c", "#8a5a2b", "#5a3517"}},
         [](const Ctx &c) {
             const Vec3d  q = Vec3d(c.q.x(), c.q.y(), c.q.z() * 0.12);
             const double r = std::hypot(q.x(), q.y()) * 1.4 + 0.5 * fbm(q * 0.8, c.seed, 3);
             const double f = frac(r);
             return f < 0.12 ? 2 : f < 0.45 ? 1 : 0;
         }},
        {{"terrazzo", "Terrazzo", "Stone and wood", {"#efe9df", "#d9534f", "#2a6f97", "#f0b429", "#3d3d3d"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(c.q * 1.2, c.seed, 0.9);
             if (cell.f1 > 0.24 + 0.2 * unit(cell.id * 31u)) return 0;
             return 1 + int(cell.id % 4);
         }},
        {{"cracks", "Cracks", "Stone and wood", {"#1e1e1e", "#d4a017"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(warp(c.q * 0.8, c.seed, 0.2), c.seed);
             return cell.f2 - cell.f1 < 0.045 ? 1 : 0;
         }},
        // --- Elements -----------------------------------------------------------------------------------------
        {{"flames", "Flames", "Elements", {"#7a0c0c", "#d63c12", "#f28c18", "#ffd23f"}},
         [](const Ctx &c) {
             const double v = 1. - c.height() + 0.45 * fbm(Vec3d(c.q.x(), c.q.y(), c.q.z() * 0.45), c.seed, 4);
             return std::clamp(int(v * 4.), 0, 3);
         }},
        {{"lava", "Lava", "Elements", {"#1a1a1a", "#8b1a00", "#ff4500", "#ffb000"}},
         [](const Ctx &c) {
             const double t = turbulence(warp(c.q * 0.6, c.seed, 0.6), c.seed + 3, 4);
             return t < 0.12 ? 3 : t < 0.2 ? 2 : t < 0.3 ? 1 : 0;
         }},
        {{"water", "Water", "Elements", {"#0b3d91", "#1f78b4", "#6fc3df", "#e8f6fb"}},
         [](const Ctx &c) {
             const double v = fbm(warp(Vec3d(c.q.x(), c.q.y(), c.q.z() * 2.), c.seed, 0.8), c.seed + 6, 4);
             return levels(v * 1.2, 4);
         }},
        {{"lightning", "Lightning", "Elements", {"#1b1f3b", "#a8c7ff"}},
         [](const Ctx &c) { return 1. - std::abs(fbm(c.q * 0.7, c.seed, 3)) > 0.95 ? 1 : 0; }},
        {{"ice", "Ice", "Elements", {"#e9f6ff", "#9fd3f2", "#4a90c2"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(c.q * 0.9, c.seed, 1.);
             if (cell.f2 - cell.f1 < 0.04) return 0;
             return unit(cell.id) < 0.5 ? 1 : 2;
         }},
        // --- Space --------------------------------------------------------------------------------------------
        {{"galaxy", "Galaxy", "Space", {"#0b0820", "#3b1f6e", "#c03fa4", "#f2f2ff"}},
         [](const Ctx &c) {
             const Vec3d q = c.q * 0.5;
             const double v = fbm(q + 1.6 * Vec3d(fbm(q, c.seed + 1, 3), fbm(q, c.seed + 2, 3), fbm(q, c.seed + 3, 3)), c.seed, 4);
             const Cell  star = voronoi(c.q * 3., c.seed + 77, 1.);
             if (star.f1 < 0.2 && unit(star.id) < 0.5) return 3;
             return std::min(levels(v, 4), 2);
         }},
        {{"stars", "Starry", "Space", {"#0d1b3d", "#ffe680", "#ffffff"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(c.q * 1.5, c.seed, 1.);
             const double u = unit(cell.id);
             if (u < 0.5 && cell.f1 < 0.25) return 1;
             if (u > 0.75 && cell.f1 < 0.2) return 2;
             return 0;
         }},
        // --- Shapes -------------------------------------------------------------------------------------------
        {{"stripes", "Stripes", "Shapes", {"#e63946", "#f1faee", "#1d3557"}},
         [](const Ctx &c) { return int(frac(c.q.z() / 3.) * 3.) % 3; }},
        {{"wavy", "Wavy bands", "Shapes", {"#264653", "#2a9d8f", "#e9c46a", "#e76f51"}},
         [](const Ctx &c) { return int(frac((c.q.z() + 0.7 * fbm(c.q * 0.5, c.seed, 3)) / 4.) * 4.) % 4; }},
        {{"dots", "Polka dots", "Shapes", {"#f7f7f7", "#e63946"}},
         [](const Ctx &c) { return voronoi(c.q, c.seed, 0.).f1 < 0.3 ? 1 : 0; }},
        {{"checker", "Checks", "Shapes", {"#111111", "#f2f2f2"}},
         [](const Ctx &c) {
             return int(std::abs(std::floor(c.q.x()) + std::floor(c.q.y()) + std::floor(c.q.z()))) % 2;
         }},
        {{"plaid", "Plaid", "Shapes", {"#9b1c1c", "#1f3b2d", "#0f0f0f", "#e8c547"}},
         [](const Ctx &c) {
             const double x = frac(c.q.x() / 2.), y = frac(c.q.y() / 2.), z = frac(c.q.z() / 2.);
             if (std::abs(x - 0.5) < 0.02 || std::abs(z - 0.5) < 0.02 || std::abs(y - 0.5) < 0.02) return 3;
             const bool a = x < 0.35 || y < 0.35, b = z < 0.35;
             return a && b ? 2 : a || b ? 1 : 0;
         }},
        {{"chevron", "Chevrons", "Shapes", {"#f4a261", "#264653", "#e9e9e9"}},
         [](const Ctx &c) {
             const double angle = std::atan2(c.q.y(), c.q.x()) / PI; // -1..1 around the object
             const double t = c.q.z() + std::abs(frac(angle * 6.) - 0.5) * 2.;
             return int(frac(t / 3.) * 3.) % 3;
         }},
        {{"mosaic", "Stained glass", "Shapes", {"#111111", "#c0392b", "#2980b9", "#f1c40f", "#27ae60", "#8e44ad"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(c.q * 0.8, c.seed, 1.);
             if (cell.f2 - cell.f1 < 0.06) return 0;
             return 1 + int(cell.id % 5);
         }},
        {{"confetti", "Confetti", "Shapes", {"#ffffff", "#ff006e", "#3a86ff", "#ffbe0b", "#8338ec"}},
         [](const Ctx &c) {
             const Cell cell = voronoi(c.q * 1.6, c.seed, 1.);
             if (cell.f1 > 0.22) return 0;
             return 1 + int(cell.id % 4);
         }},
        {{"ombre", "Ombre", "Shapes", {"#ffbe0b", "#fb5607", "#ff006e", "#8338ec"}},
         [](const Ctx &c) {
             const double v = c.height() + 0.07 * noise(c.q * 3., c.seed);
             return std::clamp(int(v * 4.), 0, 3);
         }},
    };
    return list;
}

} // namespace

const std::vector<Pattern> &patterns()
{
    static const std::vector<Pattern> list = [] {
        std::vector<Pattern> out;
        for (const Def &def : defs())
            out.push_back(def.info);
        return out;
    }();
    return list;
}

int find(const std::string &id)
{
    const std::vector<Pattern> &list = patterns();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].id == id)
            return int(i);
    return -1;
}

int sample(int pattern, const Vec3d &point, double size, uint32_t seed, const Vec3d &low, const Vec3d &high)
{
    const std::vector<Def> &list = defs();
    if (pattern < 0 || pattern >= int(list.size()))
        return 0;
    const Ctx c{point, point / std::max(size, 0.1), seed, low, high};
    return std::clamp(list[pattern].fn(c), 0, int(list[pattern].info.colours.size()) - 1);
}

std::vector<uint8_t> swatch(int pattern, double size, uint32_t seed, int w, int h, double span)
{
    std::vector<uint8_t> out(size_t(std::max(w, 0) * std::max(h, 0)), 0);
    // A plane leaning back, so patterns that run up the object show their bands too.
    const Vec3d low(0., 0., 0.), high(span, span, span);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double u = (x + 0.5) / w * span, v = (1. - (y + 0.5) / h) * span;
            out[size_t(y * w + x)] = uint8_t(sample(pattern, Vec3d(u, 0.3 * v + span * 0.2, v), size, seed, low, high));
        }
    return out;
}

namespace {

// Writes the split trees TriangleSelector::deserialize() reads: each triangle is split into four (all three sides),
// down to the detail, and each smallest triangle gets the filament at its centre. Four children of one filament
// are written as their parent instead.
struct Writer
{
    std::function<int(const Vec3d &)> state_at;
    double                            detail;
    std::vector<bool>                 bits;

    void push2(int v)
    {
        bits.push_back(v & 1);
        bits.push_back(v & 2);
    }
    void leaf(int state)
    {
        push2(0); // no split
        if (state < 3)
            push2(state);
        else {
            push2(3);
            const int n = state <= 17 ? state - 3 : 0b1111;
            for (int i = 0; i < 4; ++i)
                bits.push_back(n & (1 << i));
            if (state > 17)
                for (int i = 0; i < 4; ++i)
                    bits.push_back((state - 18) & (1 << i));
        }
    }
    // Returns the filament of a triangle written as one leaf, or -1 if it was split.
    int tree(const Vec3d &a, const Vec3d &b, const Vec3d &c, int depth)
    {
        const double longest = std::sqrt(std::max({(a - b).squaredNorm(), (b - c).squaredNorm(), (c - a).squaredNorm()}));
        if (depth == 0 || longest <= detail) {
            const int state = state_at((a + b + c) / 3.);
            leaf(state);
            return state;
        }
        const size_t start = bits.size();
        push2(3); // three sides split
        push2(0); // special side, unused for three
        const Vec3d ab = (a + b) * 0.5, bc = (b + c) * 0.5, ca = (c + a) * 0.5;
        // Children in the order TriangleSelector::perform_split() makes them, written last first.
        const int s3 = tree(ab, bc, ca, depth - 1);
        const int s2 = tree(bc, c, ca, depth - 1);
        const int s1 = tree(ab, b, bc, depth - 1);
        const int s0 = tree(a, ab, ca, depth - 1);
        if (s0 >= 0 && s0 == s1 && s0 == s2 && s0 == s3) {
            bits.resize(start);
            leaf(s0);
            return s0;
        }
        return -1;
    }
};

int depth_for(double longest, double detail)
{
    int d = 0;
    while (longest > detail && d < 10) {
        longest *= 0.5;
        ++d;
    }
    return d;
}

} // namespace

double paint(ModelObject &object, const Settings &settings)
{
    const std::vector<Def> &list = defs();
    if (object.instances.empty() || settings.pattern < 0 || settings.pattern >= int(list.size()) || settings.filaments.empty())
        return 0.;
    // In the object's own frame at its printed size, so the pattern stays put when the object moves or turns.
    const Transform3d scale = Geometry::scale_transform(object.instances.front()->get_scaling_factor());

    Vec3d low = Vec3d::Constant(std::numeric_limits<double>::max()), high = Vec3d::Constant(std::numeric_limits<double>::lowest());
    for (const ModelVolume *volume : object.volumes)
        if (volume->is_model_part()) {
            const Transform3d m = scale * volume->get_matrix();
            for (const stl_vertex &v : volume->mesh().its.vertices) {
                const Vec3d p = m * v.cast<double>();
                low           = low.cwiseMin(p);
                high          = high.cwiseMax(p);
            }
        }
    if ((high - low).minCoeff() < 0.)
        return 0.;

    // Coarser if the object would need more triangles than the budget.
    double detail = std::max(settings.detail, 0.1);
    for (int attempt = 0; attempt < 12; ++attempt) {
        double count = 0.;
        for (const ModelVolume *volume : object.volumes)
            if (volume->is_model_part()) {
                const Transform3d          m   = scale * volume->get_matrix();
                const indexed_triangle_set &its = volume->mesh().its;
                for (const stl_triangle_vertex_indices &f : its.indices) {
                    const Vec3d  a = m * its.vertices[f[0]].cast<double>(), b = m * its.vertices[f[1]].cast<double>(),
                                c = m * its.vertices[f[2]].cast<double>();
                    const double longest = std::sqrt(std::max({(a - b).squaredNorm(), (b - c).squaredNorm(), (c - a).squaredNorm()}));
                    count += std::pow(4., depth_for(longest, detail));
                }
            }
        if (count <= double(settings.budget))
            break;
        detail *= std::max(1.15, std::sqrt(std::sqrt(count / double(settings.budget))));
    }

    const std::vector<unsigned int> &filaments = settings.filaments;
    for (ModelVolume *volume : object.volumes) {
        if (!volume->is_model_part())
            continue;
        const Transform3d          m   = scale * volume->get_matrix();
        const indexed_triangle_set &its = volume->mesh().its;
        Writer writer;
        writer.detail   = detail;
        writer.state_at = [&](const Vec3d &p) {
            const int      colour   = sample(settings.pattern, p, settings.size, settings.seed, low, high);
            const unsigned filament = filaments[std::min(size_t(colour), filaments.size() - 1)];
            return std::clamp(int(EnforcerBlockerType::Extruder1) + int(filament) - 1, int(EnforcerBlockerType::Extruder1),
                              int(EnforcerBlockerType::ExtruderMax));
        };
        TriangleSelector::TriangleSplittingData data;
        data.triangles_to_split.reserve(its.indices.size());
        for (size_t i = 0; i < its.indices.size(); ++i) {
            const stl_triangle_vertex_indices &f = its.indices[i];
            const Vec3d a = m * its.vertices[f[0]].cast<double>(), b = m * its.vertices[f[1]].cast<double>(),
                        c = m * its.vertices[f[2]].cast<double>();
            const double longest = std::sqrt(std::max({(a - b).squaredNorm(), (b - c).squaredNorm(), (c - a).squaredNorm()}));
            data.triangles_to_split.emplace_back(int(i), int(writer.bits.size()));
            writer.tree(a, b, c, depth_for(longest, detail));
        }
        data.bitstream = std::move(writer.bits);
        // Loaded into a selector and written back, so the stored form is exactly what the brush would store.
        TriangleSelector selector(volume->mesh());
        selector.deserialize(data, false);
        volume->mmu_segmentation_facets.set(selector);
    }
    return detail;
}

} // namespace PatternPaint
} // namespace Slic3r
