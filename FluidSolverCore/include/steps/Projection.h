#pragma once

#include "math/dataStructures/StaggeredVectorField.h"
#include "math/dataStructures/ScalarField.h"
#include "math/dataStructures/Grid.h"
#include "math/operators/Staggered.h"

#include "domain/Domain.h"
#include "domain/ILocatableFreeSurfaceBetweenCells.h"


class Projection {
public:
	// Subtract the divergent component of the velocity field from it
	void execute(StaggeredVectorField2D& velocityField, const ScalarField2D& pressureField, const Domain& domain, float density, float timeStep) const;
	void execute(StaggeredVectorField2D& velocityField, const ScalarField2D& pressureField, const ILocatableFreeSurfaceBetweenCells& freeSurface, const Domain& domain, float density, float timeStep) const;

private:
	void projectComponent(VectorComponent C, StaggeredVectorField2D& velocityField, const ScalarField2D& pressureField, const Domain& domain, float density, float timeStep) const;
	void projectComponent(VectorComponent C, StaggeredVectorField2D& velocityField, const ScalarField2D& pressureField, const ILocatableFreeSurfaceBetweenCells& freeSurface, const Domain& domain, float density, float timeStep) const;
	
	// Computes the pressure gradient by extrapolating ghost pressures into the air to properly enforce the p = 0 boundary condition on the free surface
	float computePressureGradient(VectorComponent C, int i, int j, const ScalarField2D& pressureField, const ILocatableFreeSurfaceBetweenCells& freeSurface, const Domain& domain) const;
};
