#include "SunIllumination.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace s100::coverage
{
    std::vector<float> sunShade(const RegularGrid& grid, std::span<const float> depths, double fillValue,
        const SunPosition& sun, double exaggeration)
    {
        const std::size_t count = grid.nodeCount();
        std::vector<float> shade(count, 1.0f);
        if (grid.cols < 2 || grid.rows < 2 || depths.size() < count)
        {
            return shade;
        }

        // The size of a cell in metres, at the middle of the grid; its columns go east and its
        // rows north when the spacing is positive.
        const CellSize size = gridCellSize(grid);
        const double latitude = gridPosition(grid, (grid.cols - 1) / 2.0, (grid.rows - 1) / 2.0).lat;
        const double radians = std::numbers::pi / 180.0;
        const double east = size.lon * 111320.0 * std::max(0.01, std::cos(latitude * radians)) * (grid.spacingLon < 0 ? -1 : 1);
        const double north = size.lat * 110574.0 * (grid.spacingLat < 0 ? -1 : 1);
        if (east == 0 || north == 0)
        {
            return shade;
        }

        const double elevation = std::clamp(sun.elevation, 5.0, 90.0) * radians;
        const double azimuth = sun.azimuth * radians;
        const double lightEast = std::sin(azimuth) * std::cos(elevation);
        const double lightNorth = std::cos(azimuth) * std::cos(elevation);
        const double lightUp = std::sin(elevation);

        const auto at = [&](int col, int row) { return static_cast<std::size_t>(row) * static_cast<std::size_t>(grid.cols) + static_cast<std::size_t>(col); };
        const auto known = [&](int col, int row) {
            return col >= 0 && col < grid.cols && row >= 0 && row < grid.rows && !isNoData(depths[at(col, row)], fillValue);
        };
        // The slope of the height (the depth, upside down) along one axis: across the two
        // neighbours, or to the one there is.
        const auto slope = [&](int col, int row, int dCol, int dRow, double step) {
            const bool before = known(col - dCol, row - dRow);
            const bool after = known(col + dCol, row + dRow);
            if (!before && !after)
            {
                return 0.0;
            }
            const double from = before ? depths[at(col - dCol, row - dRow)] : depths[at(col, row)];
            const double to = after ? depths[at(col + dCol, row + dRow)] : depths[at(col, row)];
            return -(to - from) / (step * (before && after ? 2 : 1));
        };

        for (int row = 0; row < grid.rows; ++row)
        {
            for (int col = 0; col < grid.cols; ++col)
            {
                if (!known(col, row))
                {
                    continue;
                }
                const double slopeEast = slope(col, row, 1, 0, east) * exaggeration;
                const double slopeNorth = slope(col, row, 0, 1, north) * exaggeration;
                // The normal of the seabed is (-slopeEast, -slopeNorth, 1), made a unit.
                const double length = std::sqrt(slopeEast * slopeEast + slopeNorth * slopeNorth + 1);
                const double lit = (-slopeEast * lightEast - slopeNorth * lightNorth + lightUp) / length;
                shade[at(col, row)] = static_cast<float>(std::clamp(lit / lightUp, 0.4, 1.5));
            }
        }
        return shade;
    }
}
