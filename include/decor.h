#pragma once

// Procedural underwater decoration: gravel, branching coral, driftwood,
// shipwreck, starfish and shells grounded on sandHeight(x, z) across the
// 64x64 oceanarium outside the tunnel footprint.

// Compiles static decor geometry into an OpenGL display list (optional;
// drawDecor() also initializes lazily if needed).
void initDecor();

void drawDecor();
