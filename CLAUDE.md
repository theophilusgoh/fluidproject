# Fluid Simulation Project

2D Smoothed Particle Hydrodynamics (SPH) fluid simulator with real-time OpenGL rendering.

## Tech Stack

- **Language**: C++17
- **Graphics**: OpenGL 3.3 Core, GLFW 3.4, GLEW 2.2.0
- **Build**: CMake 3.16+ (dependencies fetched via FetchContent)

## Project Structure

```
include/
  fluid.h          # FluidSimulation class — particles, grid, SPH parameters
  renderer.h       # Renderer class — OpenGL context, shaders, draw calls
src/
  main.cpp         # Entry point, scene setup (walls), main loop
  fluid.cpp        # SPH physics: density, pressure, forces, integration, collisions
  renderer.cpp     # Multi-pass rendering: blob pass → water shader → wall pass
```

## Build & Run

```bash
# Windows (batch script)
build_and_run.bat

# Manual / cross-platform
mkdir build && cd build
cmake ..
cmake --build . --config Release
./Release/fluid_sim      # or ./fluid_sim on Linux
```

Dependencies (GLFW, GLEW) are fetched automatically by CMake. OpenGL must be available on the system.

## Architecture

**Physics** (`fluid.cpp`): SPH pipeline per timestep — spatial hash grid build → density/pressure computation (poly6 kernel) → force accumulation (spiky gradient + viscosity laplacian + gravity) → Euler integration → wall collisions. 4 sub-steps per frame at dt=0.001s.

**Rendering** (`renderer.cpp`): Three-pass pipeline — (1) render particles as gaussian blobs to offscreen FBO, (2) fullscreen water shader with normals, fresnel, specular, depth coloring, (3) wall geometry overlay. Shaders are embedded as string literals.

**Scene** (`main.cpp`): 2000 particles in a 50×40 grid. Hardcoded wall geometry forming a funnel → pipe → splitter → catch basins. Left-click repulses particles; Escape closes.

## Key Constants

Located in `FluidSimulation` constructor (`fluid.cpp`):
- `smoothingRadius = 16.0f` — SPH kernel support radius
- `restDensity = 1000.0f`, `gasConstant = 2000.0f` — equation of state
- `viscosity = 250.0f`, `gravity = 4900.0f`, `particleMass = 65.0f`

## Code Conventions

- No external physics or math libraries — all SPH math is hand-written
- Shaders are inline C++ string literals in `renderer.cpp`
- World coordinates match pixel coordinates (1280×960)
