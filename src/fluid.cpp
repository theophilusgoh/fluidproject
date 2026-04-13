#include "fluid.h"
#include <cstdlib>
#include <algorithm>

static constexpr float PI = 3.14159265359f;

FluidSimulation::FluidSimulation(int numParticles, float worldWidth, float worldHeight)
    : worldW(worldWidth), worldH(worldHeight)
{
    // Precompute kernel coefficients
    float h = smoothingRadius;
    h2 = h * h;
    poly6Coeff = 315.0f / (64.0f * PI * h * h * h * h * h * h * h * h * h);
    spikyGradCoeff = -45.0f / (PI * h * h * h * h * h * h);
    viscLapCoeff = 45.0f / (PI * h * h * h * h * h * h);

    // Setup spatial grid
    gridW = std::max(1, static_cast<int>(std::ceil(worldW / h)));
    gridH = std::max(1, static_cast<int>(std::ceil(worldH / h)));
    grid.resize(gridW * gridH);

    particles.resize(numParticles);
    fx.resize(numParticles, 0.0f);
    fy.resize(numParticles, 0.0f);

    // Spawn particles in a block near the top-left
    int cols = static_cast<int>(std::sqrt(numParticles));
    float spacing = smoothingRadius * 0.3f;
    float startX = worldW * 0.25f;
    float startY = worldH * 0.2f;

    for (int i = 0; i < numParticles; i++) {
        int row = i / cols;
        int col = i % cols;
        particles[i].x = startX + col * spacing;
        particles[i].y = startY + row * spacing;
        particles[i].vx = 0.0f;
        particles[i].vy = 0.0f;
        particles[i].density = 0.0f;
        particles[i].pressure = 0.0f;
    }
}

inline float FluidSimulation::kernelPoly6(float r2) const {
    if (r2 >= h2) return 0.0f;
    float diff = h2 - r2;
    return poly6Coeff * diff * diff * diff;
}

inline float FluidSimulation::kernelSpikyGrad(float r) const {
    if (r >= smoothingRadius || r < 1e-6f) return 0.0f;
    float diff = smoothingRadius - r;
    return spikyGradCoeff * diff * diff;
}

inline float FluidSimulation::kernelViscosityLap(float r) const {
    if (r >= smoothingRadius) return 0.0f;
    return viscLapCoeff * (smoothingRadius - r);
}

void FluidSimulation::buildGrid() {
    for (auto& cell : grid) cell.clear();

    float invH = 1.0f / smoothingRadius;
    int n = static_cast<int>(particles.size());
    for (int i = 0; i < n; i++) {
        int cx = std::clamp(static_cast<int>(particles[i].x * invH), 0, gridW - 1);
        int cy = std::clamp(static_cast<int>(particles[i].y * invH), 0, gridH - 1);
        grid[gridIndex(cx, cy)].push_back(i);
    }
}

void FluidSimulation::computeDensityPressure() {
    int n = static_cast<int>(particles.size());
    for (int i = 0; i < n; i++) {
        particles[i].density = 0.0f;
        forEachNeighbor(i, [&](int j) {
            float dx = particles[j].x - particles[i].x;
            float dy = particles[j].y - particles[i].y;
            float r2 = dx * dx + dy * dy;
            particles[i].density += particleMass * kernelPoly6(r2);
        });
        particles[i].pressure = gasConstant * (particles[i].density - restDensity);
    }
}

void FluidSimulation::computeForces() {
    int n = static_cast<int>(particles.size());
    for (int i = 0; i < n; i++) {
        float fpx = 0.0f, fpy = 0.0f;
        float fvx = 0.0f, fvy = 0.0f;

        forEachNeighbor(i, [&](int j) {
            if (i == j) return;
            float dx = particles[j].x - particles[i].x;
            float dy = particles[j].y - particles[i].y;
            float r2 = dx * dx + dy * dy;
            if (r2 >= h2 || r2 < 1e-12f) return;

            float r = std::sqrt(r2);
            float invR = 1.0f / r;

            // Pressure force
            float gradW = kernelSpikyGrad(r);
            float pressAvg = (particles[i].pressure + particles[j].pressure) / (2.0f * particles[j].density + 1e-6f);
            fpx += -particleMass * pressAvg * (dx * invR) * gradW;
            fpy += -particleMass * pressAvg * (dy * invR) * gradW;

            // Viscosity force
            float lapW = kernelViscosityLap(r);
            float invDens = 1.0f / (particles[j].density + 1e-6f);
            fvx += viscosity * particleMass * (particles[j].vx - particles[i].vx) * invDens * lapW;
            fvy += viscosity * particleMass * (particles[j].vy - particles[i].vy) * invDens * lapW;
        });

        fx[i] = fpx + fvx;
        fy[i] = fpy + fvy + gravity * particles[i].density;
    }
}

void FluidSimulation::integrate(float dt) {
    int n = static_cast<int>(particles.size());
    for (int i = 0; i < n; i++) {
        float invDens = 1.0f / std::max(particles[i].density, 1e-6f);
        particles[i].vx += dt * fx[i] * invDens;
        particles[i].vy += dt * fy[i] * invDens;
        particles[i].x += dt * particles[i].vx;
        particles[i].y += dt * particles[i].vy;

        // Boundary conditions — bounce off walls
        float damping = 0.3f;
        if (particles[i].x < 0.0f) {
            particles[i].x = 0.0f;
            particles[i].vx *= -damping;
        }
        if (particles[i].x > worldW) {
            particles[i].x = worldW;
            particles[i].vx *= -damping;
        }
        if (particles[i].y < 0.0f) {
            particles[i].y = 0.0f;
            particles[i].vy *= -damping;
        }
        if (particles[i].y > worldH) {
            particles[i].y = worldH;
            particles[i].vy *= -damping;
        }
    }
}

void FluidSimulation::addWall(float x1, float y1, float x2, float y2) {
    walls.push_back({x1, y1, x2, y2});
}

void FluidSimulation::collideWalls() {
    float damping = 0.3f;
    float wallThickness = 4.0f;

    for (auto& p : particles) {
        for (const auto& w : walls) {
            // Project particle onto the wall segment
            float ex = w.x2 - w.x1;
            float ey = w.y2 - w.y1;
            float len2 = ex * ex + ey * ey;
            if (len2 < 1e-12f) continue;

            float t = ((p.x - w.x1) * ex + (p.y - w.y1) * ey) / len2;
            t = std::clamp(t, 0.0f, 1.0f);

            float closestX = w.x1 + t * ex;
            float closestY = w.y1 + t * ey;

            float dx = p.x - closestX;
            float dy = p.y - closestY;
            float dist2 = dx * dx + dy * dy;

            if (dist2 < wallThickness * wallThickness && dist2 > 1e-12f) {
                float dist = std::sqrt(dist2);
                float nx = dx / dist;
                float ny = dy / dist;

                // Push particle out
                p.x = closestX + nx * wallThickness;
                p.y = closestY + ny * wallThickness;

                // Reflect velocity
                float vDotN = p.vx * nx + p.vy * ny;
                if (vDotN < 0.0f) {
                    p.vx -= (1.0f + damping) * vDotN * nx;
                    p.vy -= (1.0f + damping) * vDotN * ny;
                }
            }
        }
    }
}

void FluidSimulation::applyRepulse(float mx, float my, float radius, float strength) {
    float r2Max = radius * radius;
    for (auto& p : particles) {
        float dx = p.x - mx;
        float dy = p.y - my;
        float dist2 = dx * dx + dy * dy;
        if (dist2 < r2Max && dist2 > 1e-12f) {
            float dist = std::sqrt(dist2);
            float factor = strength * (1.0f - dist / radius);
            float invDist = 1.0f / dist;
            p.vx += dx * invDist * factor;
            p.vy += dy * invDist * factor;
        }
    }
}

void FluidSimulation::update(float dt) {
    buildGrid();
    computeDensityPressure();
    computeForces();
    integrate(dt);
    collideWalls();
}
