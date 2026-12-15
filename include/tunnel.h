#pragma once

// Builds static display lists for the walkable underwater aquarium tunnel
// (walkway, curbs, steel ribs, stringers, handrails, entrance/exit portals)
// and the outer oceanarium perimeter rim. Call once after OpenGL init.
void initTunnel();

// Draws the opaque structural tunnel geometry (walkway, curbs, ribs,
// handrails, and entrance/exit portals). Call with underwater fog disabled.
void drawTunnelStructure();

// Draws the back-to-front sorted transparent curved glass arch.
// Call in the final transparent pass with depth writes disabled.
void drawTunnelGlass(float camX, float camY, float camZ);

// Draws a subtle submerged perimeter rim around the oceanarium floor so
// exterior overview angles blend naturally into underwater fog.
void drawOceanariumBackdrop();
