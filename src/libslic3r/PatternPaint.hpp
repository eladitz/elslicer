#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Point.hpp"

namespace Slic3r {

class ModelObject;

// Elslicer: paints an object's surface with a multi-colour pattern (spots, camouflage, marble, scales, ...), one
// filament for each colour of the pattern. The patterns are solid textures, worked out from each point's position
// inside the object, so they wrap around any shape with no seams. The paint is the same multi-material paint the
// brush makes, split finely enough to follow the pattern.
namespace PatternPaint {

struct Pattern
{
    std::string              id, name, group;
    // The colours it is drawn in, as #rrggbb. Their number is how many filaments it takes.
    std::vector<std::string> colours;
};

const std::vector<Pattern> &patterns();
// -1 if there is none of that id.
int find(const std::string &id);

struct Settings
{
    int      pattern = 0;
    // The pattern's size in mm, about the width of one spot, stripe or cell.
    double   size    = 10.;
    uint32_t seed    = 1;
    // 1-based filament for each colour of the pattern.
    std::vector<unsigned int> filaments;
    // The longest edge of a painted triangle, in mm. Raised when the object would need too many.
    double   detail  = 0.4;
    // Most painted triangles across the whole object.
    size_t   budget  = 3000000;
};

// Paints every part of the object, replacing the paint on it. Returns the detail actually used, in mm.
double paint(ModelObject &object, const Settings &settings);

// The pattern drawn flat, w by h pixels covering span mm: one colour index per pixel, row by row.
std::vector<uint8_t> swatch(int pattern, double size, uint32_t seed, int w, int h, double span);

// The colour index at a point, in mm. low and high are the object's bounds, for the patterns that run from
// bottom to top.
int sample(int pattern, const Vec3d &point, double size, uint32_t seed, const Vec3d &low, const Vec3d &high);

} // namespace PatternPaint
} // namespace Slic3r
