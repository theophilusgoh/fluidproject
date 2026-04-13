#pragma once

#include <vector>
#include <cmath>
#include <algorithm>

struct Particle {
    float x, y;
    float vx, vy;
    float density;
    float pressure;
};

struct Wall {
    float x1, y1, x2, y2;
};

class FluidSimulation {
public:
    FluidSimulation(int numParticles, float worldWidth, float worldHeight);

    void update(float dt);
    void applyRepulse(float mx, float my, float radius, float strength);
    void addWall(float x1, float y1, float x2, float y2);
    const std::vector<Particle>& getParticles() const { return particles; }
    const std::vector<Wall>& getWalls() const { return walls; }

    // SPH parameters
    float restDensity = 1000.0f;
    float gasConstant = 2000.0f;
    float smoothingRadius = 16.0f;
    float viscosity = 250.0f;
    float gravity = 9800.0f * 0.5f;
    float particleMass = 65.0f;

private:
    void buildGrid();
    void computeDensityPressure();
    void computeForces();
    void integrate(float dt);
    void collideWalls();

    // SPH kernels — precomputed coefficients
    float poly6Coeff;
    float spikyGradCoeff;
    float viscLapCoeff;
    float h2; // smoothingRadius squared

    float kernelPoly6(float r2) const;
    float kernelSpikyGrad(float r) const;
    float kernelViscosityLap(float r) const;

    std::vector<Particle> particles;
    std::vector<float> fx, fy;
    std::vector<Wall> walls;

    float worldW, worldH;

    // Spatial hash grid
    int gridW, gridH;
    std::vector<std::vector<int>> grid;

    int gridIndex(int cx, int cy) const { return cy * gridW + cx; }

    template<typename F>
    void forEachNeighbor(int i, F&& func) const {
        float invH = 1.0f / smoothingRadius;
        int cx = std::clamp(static_cast<int>(particles[i].x * invH), 0, gridW - 1);
        int cy = std::clamp(static_cast<int>(particles[i].y * invH), 0, gridH - 1);

        int x0 = std::max(0, cx - 1);
        int x1 = std::min(gridW - 1, cx + 1);
        int y0 = std::max(0, cy - 1);
        int y1 = std::min(gridH - 1, cy + 1);

        for (int gy = y0; gy <= y1; gy++) {
            for (int gx = x0; gx <= x1; gx++) {
                for (int j : grid[gridIndex(gx, gy)]) {
                    func(j);
                }
            }
        }
    }
};
