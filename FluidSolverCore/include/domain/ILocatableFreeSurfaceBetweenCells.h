#pragma once

#include "math/dataStructures/Vector.h"

class ILocatableFreeSurfaceBetweenCells {
public:
    // Returns the interpolation parameter θ ∈ [0, 1] where the free surface crosses the line between the two cell centers
    virtual float getInterpolationParameterBetween(const Vec2i& cellPos1, const Vec2i& cellPos2) const = 0;
};
