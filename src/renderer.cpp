#include "renderer.h"
#include <stdexcept>
#include <string>
#include <vector>

// ── Pass 1: Render each particle as a soft gaussian blob ──

static const char* blobVertSrc = R"(
#version 330 core
layout(location = 0) in vec2 aPos;

uniform mat4 uProjection;
uniform float uPointSize;

void main() {
    gl_Position = uProjection * vec4(aPos, 0.0, 1.0);
    gl_PointSize = uPointSize;
}
)";

static const char* blobFragSrc = R"(
#version 330 core
out vec4 FragColor;

void main() {
    vec2 coord = gl_PointCoord - vec2(0.5);
    float r2 = dot(coord, coord);

    // Pure gaussian — no hard edge, fades smoothly to zero at edges
    float strength = exp(-r2 * 12.0) * 0.25;
    FragColor = vec4(strength, 0.0, 0.0, 1.0);
}
)";

// ── Pass 2: Fullscreen quad — read metaball texture, apply water look ──

static const char* waterVertSrc = R"(
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;

out vec2 vUV;

void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
    vUV = aUV;
}
)";

static const char* waterFragSrc = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uField;
uniform vec2 uTexelSize;

void main() {
    // Sample field with a 3x3 blur to smooth out per-particle bumps
    float field = 0.0;
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            field += texture(uField, vUV + vec2(float(x), float(y)) * uTexelSize * 2.0).r;
        }
    }
    field /= 9.0;

    float threshold = 0.15;
    if (field < threshold * 0.6) discard;

    // Cartoon color palette
    vec3 baseColor    = vec3(0.18, 0.55, 0.92);  // bright blue body
    vec3 darkColor    = vec3(0.10, 0.32, 0.65);  // darker shade band
    vec3 highlightCol = vec3(0.65, 0.88, 1.0);   // light highlight
    vec3 outlineColor = vec3(0.04, 0.15, 0.35);  // dark outline

    if (field >= threshold) {
        // ── Main water body — cel-shaded ──
        float edge = smoothstep(threshold, threshold + 0.02, field);

        // Hard outline at the border
        float outlineBand = 1.0 - smoothstep(threshold, threshold + 0.06, field);

        // Two-tone cel shading: light vs dark based on density
        float depth = smoothstep(0.3, 0.9, field);
        vec3 color = mix(baseColor, darkColor, step(0.45, depth));

        // Cartoon highlight stripe near the top surface
        // Use vertical gradient from field normal to place highlight
        vec2 step2 = uTexelSize * 3.0;
        float fy = texture(uField, vUV + vec2(0.0, step2.y)).r
                 - texture(uField, vUV - vec2(0.0, step2.y)).r;
        float topFacing = smoothstep(0.01, 0.06, fy);
        float highlightBand = topFacing * (1.0 - smoothstep(threshold + 0.05, threshold + 0.20, field));
        color = mix(color, highlightCol, highlightBand * 0.7);

        // Apply outline
        color = mix(color, outlineColor, outlineBand);

        FragColor = vec4(color, edge);
    } else {
        // ── Droplet — simple round blob ──
        float droplet = smoothstep(threshold * 0.5, threshold * 0.8, field)
                      * smoothstep(threshold, threshold * 0.7, field);

        vec3 color = baseColor;

        FragColor = vec4(color, droplet);
    }
}
)";

// ── Wall rendering ──

static const char* wallVertSrc = R"(
#version 330 core
layout(location = 0) in vec2 aPos;

uniform mat4 uProjection;

void main() {
    gl_Position = uProjection * vec4(aPos, 0.0, 1.0);
}
)";

static const char* wallFragSrc = R"(
#version 330 core
out vec4 FragColor;

void main() {
    FragColor = vec4(0.35, 0.38, 0.42, 1.0);
}
)";

static GLuint compileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(shader, 512, nullptr, log);
        throw std::runtime_error(std::string("Shader compile error: ") + log);
    }
    return shader;
}

static GLuint linkProgram(GLuint vs, GLuint fs) {
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint ok;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(prog, 512, nullptr, log);
        throw std::runtime_error(std::string("Shader link error: ") + log);
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

Renderer::Renderer(int windowWidth, int windowHeight, float worldWidth, float worldHeight)
    : winW(windowWidth), winH(windowHeight), worldW(worldWidth), worldH(worldHeight)
{
    if (!glfwInit())
        throw std::runtime_error("Failed to init GLFW");

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window = glfwCreateWindow(winW, winH, "2D Fluid Simulation (SPH)", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        throw std::runtime_error("Failed to create GLFW window");
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK)
        throw std::runtime_error("Failed to init GLEW");

    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_BLEND);

    initShaders();
    initBuffers();
    initFBO();
}

Renderer::~Renderer() {
    if (wallVbo) glDeleteBuffers(1, &wallVbo);
    if (wallVao) glDeleteVertexArrays(1, &wallVao);
    if (wallShader) glDeleteProgram(wallShader);
    if (particleVbo) glDeleteBuffers(1, &particleVbo);
    if (particleVao) glDeleteVertexArrays(1, &particleVao);
    if (quadVbo) glDeleteBuffers(1, &quadVbo);
    if (quadVao) glDeleteVertexArrays(1, &quadVao);
    if (fboStencil) glDeleteRenderbuffers(1, &fboStencil);
    if (fboTexture) glDeleteTextures(1, &fboTexture);
    if (fbo) glDeleteFramebuffers(1, &fbo);
    if (blobShader) glDeleteProgram(blobShader);
    if (waterShader) glDeleteProgram(waterShader);
    if (window) glfwDestroyWindow(window);
    glfwTerminate();
}

void Renderer::initShaders() {
    blobShader = linkProgram(
        compileShader(GL_VERTEX_SHADER, blobVertSrc),
        compileShader(GL_FRAGMENT_SHADER, blobFragSrc));

    waterShader = linkProgram(
        compileShader(GL_VERTEX_SHADER, waterVertSrc),
        compileShader(GL_FRAGMENT_SHADER, waterFragSrc));

    wallShader = linkProgram(
        compileShader(GL_VERTEX_SHADER, wallVertSrc),
        compileShader(GL_FRAGMENT_SHADER, wallFragSrc));

}

void Renderer::initBuffers() {
    // Particle point buffer
    glGenVertexArrays(1, &particleVao);
    glGenBuffers(1, &particleVbo);
    glBindVertexArray(particleVao);
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    // Wall buffer
    glGenVertexArrays(1, &wallVao);
    glGenBuffers(1, &wallVbo);
    glBindVertexArray(wallVao);
    glBindBuffer(GL_ARRAY_BUFFER, wallVbo);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    // Fullscreen quad
    float quad[] = {
        // pos       // uv
        -1, -1,      0, 0,
         1, -1,      1, 0,
        -1,  1,      0, 1,
         1,  1,      1, 1,
    };
    glGenVertexArrays(1, &quadVao);
    glGenBuffers(1, &quadVbo);
    glBindVertexArray(quadVao);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
}

void Renderer::initFBO() {
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    glGenTextures(1, &fboTexture);
    glBindTexture(GL_TEXTURE_2D, fboTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, winW, winH, 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTexture, 0);

    // Stencil renderbuffer for wall masking
    glGenRenderbuffers(1, &fboStencil);
    glBindRenderbuffer(GL_RENDERBUFFER, fboStencil);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, winW, winH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, fboStencil);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Framebuffer not complete");

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::buildProjection(float* proj) const {
    float l = 0.0f, r = worldW, b = worldH, t = 0.0f;
    for (int i = 0; i < 16; i++) proj[i] = 0.0f;
    proj[0]  =  2.0f / (r - l);
    proj[5]  =  2.0f / (t - b);
    proj[10] = -1.0f;
    proj[12] = -(r + l) / (r - l);
    proj[13] = -(t + b) / (t - b);
    proj[15] =  1.0f;
}

bool Renderer::shouldClose() const {
    return glfwWindowShouldClose(window);
}

void Renderer::beginFrame() {
    glfwPollEvents();
}

void Renderer::drawParticles(const std::vector<Particle>& particles, const std::vector<Wall>& walls) {
    // Upload particle positions
    std::vector<float> positions(particles.size() * 2);
    for (size_t i = 0; i < particles.size(); i++) {
        positions[i * 2 + 0] = particles[i].x;
        positions[i * 2 + 1] = particles[i].y;
    }
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(positions.size() * sizeof(float)),
                 positions.data(), GL_DYNAMIC_DRAW);

    float proj[16];
    buildProjection(proj);

    // ── Pass 1: Render blobs to FBO with stencil wall masking ──
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, winW, winH);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    // ── Pass 1a: Render thick walls into stencil buffer ──
    if (!walls.empty()) {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_ALWAYS, 1, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); // no color writes

        float stencilThickness = 62.0f; // just over half the blob point size
        std::vector<float> stencilVerts;
        stencilVerts.reserve(walls.size() * 12);
        for (const auto& w : walls) {
            float dx = w.x2 - w.x1;
            float dy = w.y2 - w.y1;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1e-6f) continue;
            float nx = -dy / len * stencilThickness;
            float ny =  dx / len * stencilThickness;
            float v0x = w.x1 - nx, v0y = w.y1 - ny;
            float v1x = w.x1 + nx, v1y = w.y1 + ny;
            float v2x = w.x2 - nx, v2y = w.y2 - ny;
            float v3x = w.x2 + nx, v3y = w.y2 + ny;
            stencilVerts.insert(stencilVerts.end(), {v0x, v0y, v1x, v1y, v2x, v2y});
            stencilVerts.insert(stencilVerts.end(), {v2x, v2y, v1x, v1y, v3x, v3y});
        }

        glUseProgram(wallShader);
        glUniformMatrix4fv(glGetUniformLocation(wallShader, "uProjection"), 1, GL_FALSE, proj);
        glBindVertexArray(wallVao);
        glBindBuffer(GL_ARRAY_BUFFER, wallVbo);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(stencilVerts.size() * sizeof(float)),
                     stencilVerts.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(stencilVerts.size() / 2));
        glBindVertexArray(0);

        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }

    // ── Pass 1b: Render blobs — only where stencil is 0 (not a wall) ──
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_EQUAL, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);

    glBlendFunc(GL_ONE, GL_ONE); // additive
    glUseProgram(blobShader);

    glUniformMatrix4fv(glGetUniformLocation(blobShader, "uProjection"), 1, GL_FALSE, proj);
    glUniform1f(glGetUniformLocation(blobShader, "uPointSize"), 120.0f);

    glBindVertexArray(particleVao);
    glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(particles.size()));
    glBindVertexArray(0);

    glDisable(GL_STENCIL_TEST);

    // ── Pass 2: Draw fullscreen quad with water shader ──
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, winW, winH);
    glClearColor(0.02f, 0.02f, 0.06f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(waterShader);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fboTexture);
    glUniform1i(glGetUniformLocation(waterShader, "uField"), 0);
    glUniform2f(glGetUniformLocation(waterShader, "uTexelSize"),
                1.0f / static_cast<float>(winW),
                1.0f / static_cast<float>(winH));

    glBindVertexArray(quadVao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
}

void Renderer::drawWalls(const std::vector<Wall>& walls) {
    if (walls.empty()) return;

    float thickness = 4.0f;

    // Build quads for each wall segment
    std::vector<float> verts;
    verts.reserve(walls.size() * 12); // 6 verts * 2 floats per wall

    for (const auto& w : walls) {
        float dx = w.x2 - w.x1;
        float dy = w.y2 - w.y1;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-6f) continue;

        // Normal perpendicular to wall
        float nx = -dy / len * thickness;
        float ny =  dx / len * thickness;

        // Two triangles forming a thick line
        // v0-v1-v2, v2-v1-v3
        float v0x = w.x1 - nx, v0y = w.y1 - ny;
        float v1x = w.x1 + nx, v1y = w.y1 + ny;
        float v2x = w.x2 - nx, v2y = w.y2 - ny;
        float v3x = w.x2 + nx, v3y = w.y2 + ny;

        verts.insert(verts.end(), {v0x, v0y, v1x, v1y, v2x, v2y});
        verts.insert(verts.end(), {v2x, v2y, v1x, v1y, v3x, v3y});
    }

    glBindBuffer(GL_ARRAY_BUFFER, wallVbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                 verts.data(), GL_DYNAMIC_DRAW);

    float proj[16];
    buildProjection(proj);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(wallShader);
    glUniformMatrix4fv(glGetUniformLocation(wallShader, "uProjection"), 1, GL_FALSE, proj);

    glBindVertexArray(wallVao);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size() / 2));
    glBindVertexArray(0);
}

void Renderer::endFrame() {
    glfwSwapBuffers(window);
}
