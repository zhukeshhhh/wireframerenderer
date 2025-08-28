# Project Report — Wireframe Renderer

## Implementation overview

The project is a small wireframe renderer split into a small math/core layer (`core.hpp`) and two front-ends: an interactive OpenGL GUI (`render_gui.cpp`) and an offline CPU image renderer (`render_file.cpp`). The core defines basic linear algebra (Vec3/Mat4), a Wavefront OBJ loader, a camera abstraction, clipping routines and projection helpers.

## Renderer core

The rendering pipeline: model space → model transform → camera (view) → near/far clipping → projection (perspective or orthographic) → NDC → pixel. `produceLineSegmentsNDC` applies model transforms, uses the camera `view` matrix to compute camera-space vertices, clips edges against near/far planes, projects to NDC and returns line segments ready for rasterization.

There are two rasterizers: the GUI uses GPU lines (VAO/VBO + tiny passthrough GLSL shaders) for good frame rates; the file renderer performs CPU rasterization with per-pixel depth testing and color interpolation, producing PNG images via `stb_image_write`.

## GUI & software design

The GUI uses GLFW + GLAD for portability. Input handling is callback-driven (mouse, scroll, framebuffer) with FPS-style camera controls (yaw/pitch, WASD, zoom), but Camera is moved using arrow keys. The design has clear separation: `core.hpp` contains pure math and transforms; front-ends handle I/O, GL setup, and UI. Window title is used for lightweight status reporting.

## Design choices & C++ features

Key design choices: operator-overloaded `Vec3` and small value-types for readable math, `Mat4` helpers for common transform matrices, `enum class` for projection mode, `std::vector` and `std::unordered_set` (custom `EdgeHash`) to deduplicate edges. Finite checks, near-zero guards improve robustness.

This structure keeps the renderer easy to reason about, test, and extend (e.g., add shading, indexed VBOs, or multithreaded CPU rasterization).
