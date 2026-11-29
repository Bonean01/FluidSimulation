#include "domain/PLIC/FluidInterface.h"

#include <array>
#include <algorithm>

#include "math/operators/FiniteDifference.h"



void FluidInterface2D::reconstruct(const ScalarField2D& volumeFractionField) {
	#pragma omp parallel for
	for (int j = 0; j < m_height; j++) {
		for (int i = 0; i < m_width; i++) {
			Vec2f normal = computeNormalAt(i, j, volumeFractionField);
			float volumeFraction = volumeFractionField.getValue(i, j);
			float intercept = computeIntercept(normal, volumeFraction);

			InterfaceData data{normal, intercept};
			this->setValue(i, j, data);
		}
	}
}



VectorComponent FluidInterface2D::computeMajorAxisAt(int i, int j, const ScalarField2D& volumeFractionField) const {
	using enum VectorComponent;

	Vec2f gradient = FiniteDifference::Central::gradient(i, j, volumeFractionField);
	float m_x = gradient.x;
	float m_y = gradient.y;
	return std::abs(m_x) > std::abs(m_y) ? X : Y;
}



Vec2f FluidInterface2D::computeNormalAt(int i, int j, const ScalarField2D& volumeFractionField) const {
	using enum VectorComponent;

	VectorComponent majorAxis = computeMajorAxisAt(i, j, volumeFractionField);
	
	float currentVolumeFraction = volumeFractionField.getValue(i, j);
	if (currentVolumeFraction == 0.0f || currentVolumeFraction == 1.0f) return { 0.0f, 0.0f };
	
	float cellWidth = volumeFractionField.cellWidth();
	auto aproxLengths = std::array<float, 3>{};

	for (int k = -1; k <= 1; k++) {
		for (int l = -1; l <= 1; l++) {
			int posX = i;
			int posY = j;

			if (majorAxis == X) { posX += l; }
			else { posX += k; }

			if (majorAxis == Y) { posY += l; }
			else { posY += k; }

			float volumeFraction = volumeFractionField.getValue(posX, posY);
			aproxLengths[static_cast<size_t>(k) + 1] += volumeFraction * cellWidth;
		}
	}

	float diff;
	if (aproxLengths[0] < aproxLengths[2]) {
		// Use right + center (forward diff)
		diff = aproxLengths[2] - aproxLengths[1];
	}
	else {
		// Use center + left (backward diff)
		diff = aproxLengths[1] - aproxLengths[0];
	}

	Vec2f gradient = FiniteDifference::Central::gradient(i, j, volumeFractionField);
	Vec2f gradientSign = { gradient.x < 0 ? -1.0f : 1.0f, 
						   gradient.y < 0 ? -1.0f : 1.0f };
	if (majorAxis == X) 
		return { -gradientSign.x, -diff / cellWidth };
	else 
		return { -diff / cellWidth, -gradientSign.y };
}



/* Computes the intercept for the specific case of a normal with positive components */
float FluidInterface2D::computeIntercept(float slope, float volumeFraction) const {
	if (volumeFraction == 0 || volumeFraction == 1) return 0.0f;

	slope = std::abs(slope) + std::numeric_limits<float>::epsilon();

	float triangular = triangularCase(slope, volumeFraction);
	float trapezoidal = trapezoidalCase(slope, volumeFraction);
	float pentagonal = pentagonalCase(slope, volumeFraction);
	float frustum = frustumCase(slope, volumeFraction);

	bool isTriValid = triangular / slope <= 1 && triangular <= 1;
	bool isTrapValid = trapezoidal / slope > 1 && trapezoidal <= 1;
	bool isPentValid = pentagonal / slope > 1 && pentagonal > 1;
	bool isFrustumValid = frustum / slope <= 1 && frustum > 1;

	if (isTriValid) return triangular;
	else if (isTrapValid) return trapezoidal;
	else if (isPentValid) return pentagonal;
	else if (isFrustumValid) return frustum;
	else return std::numeric_limits<float>::infinity();
}



float FluidInterface2D::computeIntercept(const Vec2f& normal, float volumeFraction) const {
	using enum VectorComponent;

	float normalY = normal.y;
	if (normalY == 0.0f) normalY = std::numeric_limits<float>::epsilon();

	float slope = normal.x / normalY;
	float effectiveVolumeFraction = normal.y > 0 ? volumeFraction : 1 - volumeFraction;
	if (slope >= 0) return computeIntercept(slope, effectiveVolumeFraction);
	else return computeIntercept(-slope, effectiveVolumeFraction) + slope;
}



Vec2i FluidInterface2D::getCellPos(const VectorComponent& C, int i, int j, float velocity) const {
    using enum VectorComponent;

    if (velocity > 0)
        if (C == X) return { i - 1, j };
        else return { i, j - 1 };
    else return { i, j };
}



float FluidInterface2D::computeFluxAt(const VectorComponent& C, int i, int j, const StaggeredVectorField2D& velocityField, const ScalarField2D& volumeFractionField, float cellWidth, float timeStep) const {
    using enum VectorComponent;

    float velocity = velocityField.getEdgeValue(C, i, j);
    float scaledSpeed = std::abs(timeStep / cellWidth * velocity);

    Vec2i cellPos = getCellPos(C, i, j, velocity);
    InterfaceData data = getValue(cellPos);
    
    float volumeFraction = volumeFractionField.getValue(cellPos);
    float intercept = data.intercept;
	float slope = data.normal.x / data.normal.y;
    bool isFluidBelow = data.normal.y > 0;

	float normalizedFlux = 0.0f;

    // left or bottom
    if (velocity < 0) {
        if (C == X) normalizedFlux = -computeNormalizedFlux(volumeFraction, scaledSpeed, (intercept - 1) / slope, -1 / slope, slope > 0 ? isFluidBelow : !isFluidBelow);
        else normalizedFlux = -computeNormalizedFlux(volumeFraction, scaledSpeed, intercept, slope, isFluidBelow);
    }
    // right and top
    else if (velocity > 0) {
        if (C == X) normalizedFlux = computeNormalizedFlux(volumeFraction, scaledSpeed, 1 - intercept / slope, -1 / slope, slope < 0 ? isFluidBelow : !isFluidBelow);
        else normalizedFlux = computeNormalizedFlux(volumeFraction, scaledSpeed, 1 - intercept, -slope, !isFluidBelow);
    }

	float cellVolume = cellWidth * cellWidth;
	return normalizedFlux * cellVolume / timeStep;
}



void FluidInterface2D::computeFluxes(VectorComponent C, StaggeredGrid2D<float>& result, const StaggeredVectorField2D& velocityField, const ScalarField2D& volumeFractionField, float timeStep) const {
	using enum VectorComponent;

	int width = velocityField.width();
	int height = velocityField.height();
	float cellWidth = velocityField.cellWidth();

	#pragma omp parallel for
	for (int j = 0; j < height; j++) {
		for (int i = 0; i < width; i++) {
			float flux = computeFluxAt(C, i, j, velocityField, volumeFractionField, cellWidth, timeStep);
			result.setEdgeValue(C, i, j, flux);
		}
	}
}



/* Computes flux scaled by Δt / ΔΩ for the specific case of a downward velocity
* PRECONDITION: speed must be scaled by Δt / Δx
*/
float FluidInterface2D::computeNormalizedFlux(float volumeFraction, float scaledSpeed, float intercept, float slope, bool isFluidBelow) const {
	if (volumeFraction == 0.0f) return 0.0f;
	if (volumeFraction == 1.0f) return scaledSpeed;

    float fluxBelow = intersectsVelocity(scaledSpeed, intercept, slope) 
        ? upperBound(volumeFraction, scaledSpeed, intercept, isFluidBelow) - computeExcess(scaledSpeed, intercept, slope)
        : lowerBound(volumeFraction, scaledSpeed, isFluidBelow);
    
    float fluxAbove = scaledSpeed - fluxBelow;

    return isFluidBelow ? fluxBelow : fluxAbove;
}



bool FluidInterface2D::intersectsVelocity(float scaledSpeed, float intercept, float slope) const {
    Vec2f intersectionPoint = { (intercept - scaledSpeed) / slope, scaledSpeed };
    return 0 < intersectionPoint.x && intersectionPoint.x < 1
        && 0 < intersectionPoint.y && intersectionPoint.y < 1;
}



float FluidInterface2D::lowerBound(float volumeFraction, float scaledSpeed, bool isFluidBelow) const {
    return std::min(isFluidBelow ? volumeFraction : 1 - volumeFraction, scaledSpeed);
}



float FluidInterface2D::upperBound(float volumeFraction, float scaledSpeed, float intercept, bool isFluidBelow) const {
    if (intercept < scaledSpeed)
        return scaledSpeed;
    else
        return isFluidBelow ? volumeFraction : 1 - volumeFraction;
}



float FluidInterface2D::computeExcess(float scaledSpeed, float intercept, float slope) const {
    float min = std::min(scaledSpeed, intercept);
    float max = std::max(scaledSpeed, intercept);
    float a = std::max(0.0f, min);
    float b = std::min(max, 1.0f);

    return (b - a) * (2 * intercept - a - b) / (2 * slope);
}



// This doesn't work properly cause the normal can will be zero in cells that 
// don't contain the interface
Vec2f FluidInterface2D::sampleNormalBilinear(float x, float y) const {
	x = std::clamp(x, 0.0f, (float)m_width - 2.0f);
	y = std::clamp(y, 0.0f, (float)m_height - 2.0f);

	int x1 = (int)std::floor(x - 0.5f);
	int x2 = x1 + 1;
	int y1 = (int)std::floor(y - 0.5f);
	int y2 = y1 + 1;
	float tX = x - x1 - 0.5f;
	float tY = y - y1 - 0.5f;

	Vec2f A = getValue(x1, y1).normal;
	Vec2f B = getValue(x2, y1).normal;
	Vec2f C = getValue(x1, y2).normal;
	Vec2f D = getValue(x2, y2).normal;

	return Vec2f::biLerp(A, B, C, D, tX, tY);
}



std::pair<Vec2f, Vec2f> FluidInterface2D::getInterfaceIntersectionsWithCell(int i, int j) const {
	const InterfaceData& interfaceData = getValue(i, j);

	Vec2f normal = interfaceData.normal;
	float intercept = interfaceData.intercept;

	if (normal.x == 0.0f && normal.y == 0.0f) return {{ 0.0f, 0.0f }, { 0.0f, 0.0f }};
	float slope = normal.x / (normal.y == 0.0f ? std::numeric_limits<float>::epsilon() : normal.y);

	float Ax = 0;
	if (intercept < 0) Ax = intercept / slope;
	if (intercept > 1) Ax = (intercept - 1) / slope;
	float Ay = std::clamp(intercept, 0.0f, 1.0f);
	Vec2f A = { Ax, Ay };

	float Bx = 1;
	if (intercept - slope < 0) Bx = intercept / slope;
	if (intercept - slope > 1) Bx = (intercept - 1) / slope;
	float By = std::clamp(intercept - slope, 0.0f, 1.0f);
	Vec2f B = { Bx, By };

	return { A, B };
}



float FluidInterface2D::getInterpolationParameterBetween(const Vec2i& cellPos1, const Vec2i& cellPos2) const {
	using enum VectorComponent;
	
	InterfaceData a = getValue(cellPos1);
	InterfaceData b = getValue(cellPos2);

	float yNormalA = a.normal.y != 0.0f ? a.normal.y : std::numeric_limits<float>::epsilon();
	float slopeA = -a.normal.x / yNormalA;
	float heightA = std::clamp(slopeA * 0.5f + a.intercept, 0.0f, 1.0f);

	float yNormalB = -b.normal.y != 0.0f ? b.normal.y : std::numeric_limits<float>::epsilon();
	float slopeB = b.normal.x / yNormalB;
	float heightB = std::clamp(slopeB * 0.5f + b.intercept, 0.0f, 1.0f);

	float slope = heightB - heightA;
	float intercept = cellPos1.y - slope * cellPos1.x;

	VectorComponent axis = cellPos1.x - cellPos2.x < cellPos1.y - cellPos2.y ? Y : X;
	float intersection = axis == X
		? (0.5f - intercept) / slope 
		: slope * 0.5 + intercept;

	return intersection - 0.5f;
}
