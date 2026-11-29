#include "steps/Projection.h"

#include <omp.h>

#include "utils/profiling/ScopeProfiler.h"


void Projection::execute(StaggeredVectorField2D& velocityField, const ScalarField2D& pressureField, const Domain& domain, float density, float timeStep) const {
	ScopeProfiler p{ "Projection" };
	using enum VectorComponent;

	projectComponent(X, velocityField, pressureField, domain, density, timeStep);
	projectComponent(Y, velocityField, pressureField, domain, density, timeStep);	
}


void Projection::projectComponent(VectorComponent C, StaggeredVectorField2D& velocityField, const ScalarField2D& pressureField, const Domain& domain, float density, float timeStep) const {
	int width = velocityField.getValuesWidth(C);
	int height = velocityField.getValuesHeight(C);
		
	#pragma omp parallel for
	for (int j = 0; j < height; j++) {
		for (int i = 0; i < width; i++) {
			if (not domain.isFluidEdge(C, i, j)) continue;
			if (domain.hasEdgePrescribedVelocity(C, i, j)) continue;

			float gradient = Staggered::gradient(C, i, j, pressureField);
			float currentVel = velocityField.getEdgeValue(C, i, j);
			float resultingVel = currentVel - gradient * timeStep / density;
			velocityField.setEdgeValue(C, i, j, resultingVel);
		}
	}
}


void Projection::execute(StaggeredVectorField2D& velocityField, const ScalarField2D& pressureField, const ILocatableFreeSurfaceBetweenCells& freeSurface, const Domain& domain, float density, float timeStep) const {
	using enum VectorComponent;

	projectComponent(X, velocityField, pressureField, freeSurface, domain, density, timeStep);
	projectComponent(Y, velocityField, pressureField, freeSurface, domain, density, timeStep);
}


void Projection::projectComponent(VectorComponent C, StaggeredVectorField2D& velocityField, const ScalarField2D& pressureField, const ILocatableFreeSurfaceBetweenCells& freeSurface, const Domain& domain, float density, float timeStep) const {
	int width = velocityField.getValuesWidth(C);
	int height = velocityField.getValuesHeight(C);
		
	#pragma omp parallel for
	for (int j = 0; j < height; j++) {
		for (int i = 0; i < width; i++) {
			if (not domain.isFluidEdge(C, i, j)) continue;
			if (domain.hasEdgePrescribedVelocity(C, i, j)) continue;

			float gradient = computePressureGradient(C, i, j, pressureField, freeSurface, domain);
			float currentVel = velocityField.getEdgeValue(C, i, j);
			float resultingVel = currentVel - gradient * timeStep / density;
			velocityField.setEdgeValue(C, i, j, resultingVel);
		}
	}
}


float Projection::computePressureGradient(VectorComponent C, int i, int j, const ScalarField2D& pressureField, const ILocatableFreeSurfaceBetweenCells& freeSurface, const Domain& domain) const {
	using enum VectorComponent;
	using enum CellType;

	int pos0X = C == X ? i - 1 : i;
	int pos0Y = C == Y ? j - 1 : j;
	Vec2i pos0 = { pos0X, pos0Y };
	Vec2i pos1 = { i, j };

	CellType cellType0 = domain.getCell(pos0).cellType;
	CellType cellType1 = domain.getCell(pos1).cellType;

	if (cellType0 == cellType1 || (cellType0 != Fluid && cellType1 != Fluid))
		return Staggered::gradient(C, i, j, pressureField);

	float t = freeSurface.getInterpolationParameterBetween(pos0, pos1);
	t = std::min(1e-06f, t);

	float fluidPressure = cellType0 == Fluid
		? fluidPressure = pressureField.getValue(pos0)
		: pressureField.getValue(pos1);
	float ghostPressure = (t - 1) / t * fluidPressure;

	float dx = pressureField.cellWidth();
	return cellType0 == Fluid
		? (ghostPressure - fluidPressure) / dx
		: (fluidPressure - ghostPressure) / dx;
}
