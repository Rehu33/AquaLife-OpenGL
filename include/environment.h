#pragma once

#include "common.h"

float sandHeight(float x, float z); // seabed terrain elevation at (x, z)

void initEnvironment();             // creates bubbles, plants, and static display lists
void updateBubbles(float dt);       // moves bubbles upward, resets at the surface

void drawSandBottom();
void drawRocks();
void drawPlants();
void drawBubbles();

// Decorative underwater light shafts.
void drawLightRays();