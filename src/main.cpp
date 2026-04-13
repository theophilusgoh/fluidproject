#include "fluid.h"
#include "renderer.h"
#include <iostream>
#include <string>

int main() {
    const int WINDOW_W = 1280;
    const int WINDOW_H = 960;
    const float WORLD_W = 1280.0f;
    const float WORLD_H = 960.0f;
    const int NUM_PARTICLES = 2000;
    const float DT = 0.001f;

    try {
        Renderer renderer(WINDOW_W, WINDOW_H, WORLD_W, WORLD_H);
        FluidSimulation sim(NUM_PARTICLES, WORLD_W, WORLD_H);

        // Funnel at the top — angled walls converging to a narrow gap
        sim.addWall(200, 250, 550, 400);   // left funnel wall
        sim.addWall(1080, 250, 730, 400);  // right funnel wall

        // Vertical pipe below the funnel
        sim.addWall(550, 400, 550, 600);   // left pipe wall
        sim.addWall(730, 400, 730, 600);   // right pipe wall

        // Splitter — two angled walls at the bottom of the pipe
        sim.addWall(550, 600, 350, 750);   // left split
        sim.addWall(730, 600, 930, 750);   // right split

        // Catch basins at the bottom
        sim.addWall(200, 750, 350, 750);   // left basin floor
        sim.addWall(350, 750, 350, 900);   // left basin right wall
        sim.addWall(200, 750, 200, 900);   // left basin left wall

        sim.addWall(930, 750, 1080, 750);  // right basin floor
        sim.addWall(930, 750, 930, 900);   // right basin left wall
        sim.addWall(1080, 750, 1080, 900); // right basin right wall

        double lastTime = glfwGetTime();
        int frameCount = 0;

        while (!renderer.shouldClose()) {
            // FPS counter in title bar
            double now = glfwGetTime();
            frameCount++;
            if (now - lastTime >= 0.5) {
                double fps = frameCount / (now - lastTime);
                std::string title = "2D Fluid Simulation (SPH) - FPS: " + std::to_string(static_cast<int>(fps));
                glfwSetWindowTitle(renderer.getWindow(), title.c_str());
                frameCount = 0;
                lastTime = now;
            }

            // Mouse repulsion
            if (glfwGetMouseButton(renderer.getWindow(), GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
                double mx, my;
                glfwGetCursorPos(renderer.getWindow(), &mx, &my);
                sim.applyRepulse(static_cast<float>(mx), static_cast<float>(my), 150.0f, 200.0f);
            }

            // Sub-step the simulation for stability
            for (int i = 0; i < 4; i++) {
                sim.update(DT);
            }

            renderer.beginFrame();
            renderer.drawParticles(sim.getParticles(), sim.getWalls());
            renderer.drawWalls(sim.getWalls());
            renderer.endFrame();

            if (glfwGetKey(renderer.getWindow(), GLFW_KEY_ESCAPE) == GLFW_PRESS)
                glfwSetWindowShouldClose(renderer.getWindow(), GLFW_TRUE);
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
