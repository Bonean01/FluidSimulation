#pragma once

#include "math/dataStructures/Vector.h"
#include "math/dataStructures/Grid.h"
#include "math/dataStructures/StaggeredVectorField.h"
#include "math/dataStructures/ScalarField.h"

#include "domain/ILocatableFreeSurfaceBetweenCells.h"


struct InterfaceData {
    Vec2f normal;
    float intercept;
};


class FluidInterface2D : public Grid2D<InterfaceData>, public ILocatableFreeSurfaceBetweenCells {
public:
    FluidInterface2D(int width, int height) 
        : Grid2D(width, height, 1.0f) {}

    void reconstruct(const ScalarField2D& volumeFractionField);
    float computeFluxAt(const VectorComponent& C, int i, int j, const StaggeredVectorField2D& velocityField, const ScalarField2D& volumeFractionField, float cellWidth, float timeStep) const;
    void computeFluxes(VectorComponent C, StaggeredGrid2D<float>& result, const StaggeredVectorField2D& velocityField, const ScalarField2D& volumeFractionField, float timeStep) const;

    Vec2f sampleNormalBilinear(const Vec2f& position) const { return sampleNormalBilinear(position.x, position.y); }
    Vec2f sampleNormalBilinear(float x, float y) const;
    std::pair<Vec2f, Vec2f> getInterfaceIntersectionsWithCell(int i, int j) const;

    float getInterpolationParameterBetween(const Vec2i& cellPos1, const Vec2i& cellPos2) const override;


private:
    VectorComponent computeMajorAxisAt(int i, int j, const ScalarField2D& volumeFractionField) const;
    Vec2f computeNormalAt(int i, int j, const ScalarField2D& volumeFractionField) const;
    float computeIntercept(float slope, float volumeFraction) const;
    float computeIntercept(const Vec2f& normal, float volumeFraction) const;
    float computeNormalizedFlux(float volumeFraction, float scaledSpeed, float intercept, float slope, bool isFluidBelow) const;

    float triangularCase(float m, float f) const { return std::sqrt(2.0f * m * f); }
    float trapezoidalCase(float m, float f) const { return f + m / 2.0f; }
    float pentagonalCase(float m, float f) const { return m * (1 - std::sqrt(2 * (1 - f) / m)) + 1; }
    float frustumCase(float m, float f) const { return m * f + 0.5f; }

    Vec2i getCellPos(const VectorComponent& C, int i, int j, float speed) const;

    bool intersectsVelocity(float scaledSpeed, float intercept, float slope) const;
    float lowerBound(float volumeFraction, float scaledSpeed, bool isFluidBelow) const;
    float upperBound(float volumeFraction, float scaledSpeed, float intercept, bool isFluidBelow) const;
    float computeExcess(float scaledSpeed, float intercept, float slope) const;
};
