#pragma once

// Create the underwater suspended particles across the oceanarium.
void initParticles();

// Update particle positions using elapsed time.
void updateParticles(float dt);

// Draw particles inside the oceanarium (excluding the walkable tunnel).
void drawParticles();
