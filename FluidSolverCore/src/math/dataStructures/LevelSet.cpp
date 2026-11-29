#include <cmath>
#include <limits>

#include "math/dataStructures/LevelSet.h"
#include "utils/profiling/ScopeProfiler.h"

#include <iostream>


void LevelSet2D::update(const std::vector<MarkerParticle>& markerParticles, unsigned int depth) {
    ScopeProfiler p{ "Updating Fluid Surface" };

    initializeFromMarkerParticles(markerParticles);
    smooth();
    resetSurfaceData();
    setClosestCellsSD();
    populateWithClosestNeighbours(m_unknownsQueue);
    calculateSDF(depth);
}


const Vec2f* LevelSet2D::getClosestSurfacePoint(int i, int j) const {
    const SurfaceData& surfaceData = m_surfaceData.getValue(i, j);
    const Vec2f* res = &surfaceData.closestSurfacePointPos;
    return surfaceData.known ? res : nullptr;
}


std::array<SurfaceData*, 8> LevelSet2D::getNeighbours(int posX, int posY) {
    auto res = std::array<SurfaceData*, 8>{};
    for (int k = 0; k < neighbourRelativePositions.size(); k++) {
        auto& neighbourRelativePos = neighbourRelativePositions[k];
        int i = posX + neighbourRelativePos.x;
        int j = posY + neighbourRelativePos.y;

        if (0 <= i && i < m_width && 0 <= j && j < m_height) {
            res[k] = &m_surfaceData.at(i, j);
        }
    }
    return res;
}


std::array<float, 8> LevelSet2D::getNeighbourSignedDistances(int posX, int posY) {
    auto res = std::array<float, 8>{};
    for (int i = 0; i < res.size(); i++) { res[i] = std::numeric_limits<float>::infinity(); }

    auto neighbours = getNeighbours(posX, posY);
    float currentLS = this->getValue(posX, posY);

    for (int k = 0; k < neighbours.size(); k++) {
        auto& neighbour = neighbours[k];
        auto& neighbourRelativePos = neighbourRelativePositions[k];
        float neighbourLS = this->getValue(posX + neighbourRelativePos.x, posY + neighbourRelativePos.y);

        if (std::signbit(neighbourLS) != std::signbit(currentLS)) {
            float t = currentLS / (currentLS - neighbourLS);
            float distance = t * neighbourRelativePos.magnitude();
            float signedDistance = currentLS < 0 ? -distance : distance;
            res[k] = signedDistance;
        }
    }
    return res;
}


unsigned int LevelSet2D::getNeighbourDepth(SurfaceData* neighbour) {
    unsigned int minDepth = std::numeric_limits<int>::max();
    for (auto* ady : getNeighbours(*neighbour)) {
        if (ady != nullptr && ady->depth < minDepth) minDepth = ady->depth;
    }
    return minDepth + 1;
}


SurfaceData* LevelSet2D::extractNext(MinHeapPQ& queue) {
    SurfaceData* next = queue.top().surfaceData;
    queue.pop();
    return next;
}


bool LevelSet2D::isInsideFluid(const SurfaceData& current) {
    int posX = current.position.x;
    int posY = current.position.y;

    return this->getValue(posX, posY) < 0;
}


void LevelSet2D::initializeFromMarkerParticles(const std::vector<MarkerParticle>& markerParticles) {
    // Set cells with makers to -1 and cells without them to +1
    #pragma omp parallel for
    for (int j = 0; j < m_height; j++) {
        for (int i = 0; i < m_width; i++) {
            this->setValue(i, j, 1.0f);
        }
    }

    #pragma omp parallel for
    for (int i = 0; i < markerParticles.size(); i++) {
        const MarkerParticle& particle = markerParticles.at(i);
        int cellPosX = static_cast<int>(std::floor(particle.position.x));
        int cellPosY = static_cast<int>(std::floor(particle.position.y));
        this->setValue(cellPosX, cellPosY, -1.0f);
    }
}


typedef std::array<std::array<float, 3>, 3> Matrix3x3;

void LevelSet2D::smooth() {
    constexpr Matrix3x3 weights = {{
		{1.0f, 2.0f, 1.0f},
		{2.0f, 4.0f, 2.0f},
		{1.0f, 2.0f, 1.0f}
	}};

    #pragma omp parallel for
    for (int j = 0; j < m_height; j++) {
        for (int i = 0; i < m_width; i++) {
            const SurfaceData& current = m_surfaceData.getValue(i, j);
            auto neighbours = getNeighbours(current);

            float currentLS = getValue(current.position.x, current.position.y);
            float weightedSum = weights[1][1] * currentLS;
            float weightSum = weights[1][1];

            for (auto& neighbour : neighbours) {
                if (neighbour == nullptr) continue;
                Vec2i relativePos = neighbour->position - current.position;
                float weight = weights[relativePos.x + 1][relativePos.y + 1];
                float neighbourLS = getValue(neighbour->position.x, neighbour->position.y);
                weightSum += weight;
                weightedSum += weight * neighbourLS;
            }

            setValue(i, j, weightedSum / weightSum);
        }
    }
}


void LevelSet2D::resetSurfaceData() {
    #pragma omp parallel for
    for (int j = 0; j < m_height; j++) {
        for (int i = 0; i < m_width; i++) {
            SurfaceData& current = m_surfaceData.at(i, j);
            current.known = false;
            current.estimatedSD = std::numeric_limits<float>::infinity();
            current.depth = std::numeric_limits<int>::max();
            current.position = { i, j };
        }
    }
}


void LevelSet2D::setClosestCellsSD() {
    // Calculate where the linear interpolant becomes 0 (between neighbouring cells where the sign changes),
    // calculate the distances and set the current cell to the minimum of them
    #pragma omp parallel for
    for (int j = 0; j < m_height; j++) {
        for (int i = 0; i < m_width; i++) {
            auto neighbourSDs = getNeighbourSignedDistances(i, j);

            // obtain the minimum distance and the relative position of the closest surface point
            float minDistance = std::abs(neighbourSDs[0]);
            Vec2i minRelPos = neighbourRelativePositions[0];

            for (int k = 1; k < neighbourSDs.size(); k++) {
                float distance = std::abs(neighbourSDs[k]);
                if (distance < minDistance) {
                    minDistance = distance;
                    minRelPos = neighbourRelativePositions[k];
                }
            }

            SurfaceData& current = m_surfaceData.at(i, j);
            float currentLS = this->getValue(i, j);

            if (minDistance != std::numeric_limits<float>::infinity()) {
                current.estimatedSD = currentLS < 0 ? -minDistance : minDistance;
                current.closestSurfacePointPos = static_cast<Vec2f>(current.position) + static_cast<Vec2f>(minRelPos) / minRelPos.magnitude() * minDistance;
                current.known = true;
                current.depth = 1;
            }
        }
    }
}


void LevelSet2D::populateWithClosestNeighbours(MinHeapPQ& queue) {
    // Append neighbouring cells to a priority queue keyed by known distance
    // we need a mutex for controlling access to the queue
    for (int j = 0; j < m_height; j++) {
        for (int i = 0; i < m_width; i++) {
            const SurfaceData& current = m_surfaceData.getValue(i, j);
            if (!current.known) continue;

            auto neighbours = getNeighbours(current);
            for (SurfaceData* neighbour : neighbours) {
                if (neighbour == nullptr) continue;
                if (!neighbour->known && !neighbour->inQueue) {
                    neighbour->estimatedSD = current.estimatedSD;
                    neighbour->inQueue = true;
                    neighbour->depth = 2;
                    queue.emplace(neighbour);
                }
            }
        }
    }
}


void LevelSet2D::calculateSDF(unsigned int depth) {
    while (!m_unknownsQueue.empty()) {
        SurfaceData* current = extractNext(m_unknownsQueue);
        if (current == nullptr) continue;

        current->known = true;
        current->inQueue = false;

        float minDist = std::numeric_limits<float>::infinity();

        // Iterate over all neighbours (3x3)
        for (SurfaceData* neighbour : getNeighbours(*current)) {
            if (neighbour == nullptr) continue;

            if (neighbour->known) {
                float distance = (neighbour->closestSurfacePointPos - static_cast<Vec2f>(current->position)).magnitude();

                // If current is closer than a neighbour mark the neighbour as unknown again
                if (distance < std::abs(neighbour->estimatedSD)) {
                    neighbour->known = false;
                    neighbour->inQueue = true;
                    m_unknownsQueue.emplace(neighbour);
                }
                // Take the closest point to the surface and its distance
                if (distance < minDist) {
                    minDist = distance;
                    current->closestSurfacePointPos = neighbour->closestSurfacePointPos;
                }
            }
            else {
                // If the max depth hasn't been reached add the unknown neighbours to the queue
                if (neighbour->inQueue) continue;

                neighbour->depth = getNeighbourDepth(neighbour);
                if (neighbour->depth <= depth) {
                    neighbour->inQueue = true;
                    m_unknownsQueue.emplace(neighbour);
                }
            }
        }

        // Determine if current is inside or outside and set it's signed distance
        float signedDistance = isInsideFluid(*current) ? -minDist : minDist;
        current->estimatedSD = signedDistance;
    }


    #pragma omp parallel for
    for (int j = 0; j < m_height; j++) {
        for (int i = 0; i < m_width; i++) {
            const SurfaceData& current = m_surfaceData.getValue(i, j);
            this->setValue(i, j, current.estimatedSD);
        }
    }
}


float LevelSet2D::getInterpolationParameterBetween(const Vec2i& cellPos1, const Vec2i& cellPos2) const {
    float a = getValue(cellPos1);
    float b = getValue(cellPos2);
    return a / (a - b);
}
