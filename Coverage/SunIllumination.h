#pragma once

#include "RegularGrid.h"

#include <span>
#include <vector>

// Sun illumination of a grid of depths (S-98 Appendix D, D-1.1): the seabed lit from one
// direction, so that its relief is seen in the depth shades. Independent of any drawing back
// end; CoverageRaster takes the result.
namespace s100::coverage
{
    // Where the sun is, in degrees: the azimuth clockwise from north it shines from, and its
    // elevation above the horizon. The same for everything drawn.
    struct SunPosition
    {
        double azimuth = 315;
        double elevation = 45;

        friend bool operator==(const SunPosition&, const SunPosition&) = default;
    };

    // How much steeper than it is the seabed is taken to be: its slopes are slight.
    inline constexpr double SunReliefExaggeration = 5.0;

    // The brightness of each node of a grid of depths (positive down) under the sun: 1 where the
    // seabed is level, more where it faces the sun and less where it faces away, from 0.4 to
    // 1.5. A node without a depth, or with no neighbour to take a slope from, has 1.
    [[nodiscard]] std::vector<float> sunShade(const RegularGrid& grid, std::span<const float> depths, double fillValue,
        const SunPosition& sun, double exaggeration = SunReliefExaggeration);
}
