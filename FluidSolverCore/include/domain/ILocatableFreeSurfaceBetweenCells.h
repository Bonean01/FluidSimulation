#include "math/dataStructures/Vector.h"

class ILocatableFreeSurfaceBetweenCells {
    ILocatableFreeSurfaceBetweenCells() = delete;
    virtual float freeSurfaceBetween(const Vec2i& cellPos1, const Vec2i& cellPos2) = 0;
};
