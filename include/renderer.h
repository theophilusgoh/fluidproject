#pragma once

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <vector>
#include "fluid.h"

class Renderer {
public:
    Renderer(int windowWidth, int windowHeight, float worldWidth, float worldHeight);
    ~Renderer();

    bool shouldClose() const;
    void beginFrame();
    void drawParticles(const std::vector<Particle>& particles, const std::vector<Wall>& walls);
    void drawWalls(const std::vector<Wall>& walls);
    void endFrame();
    GLFWwindow* getWindow() const { return window; }

private:
    GLFWwindow* window = nullptr;
    int winW, winH;
    float worldW, worldH;

    // Pass 1: render particles as soft blobs to FBO
    GLuint blobShader = 0;
    GLuint particleVao = 0;
    GLuint particleVbo = 0;

    // Offscreen FBO for metaball field
    GLuint fbo = 0;
    GLuint fboTexture = 0;
    GLuint fboStencil = 0;

    // Pass 2: fullscreen quad with water shader
    GLuint waterShader = 0;
    GLuint quadVao = 0;
    GLuint quadVbo = 0;

    // Wall rendering
    GLuint wallShader = 0;
    GLuint wallVao = 0;
    GLuint wallVbo = 0;

    void initShaders();
    void initBuffers();
    void initFBO();

    void buildProjection(float* proj) const;
};
