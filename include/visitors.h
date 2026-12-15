#pragma once

#include "common.h"
#include "fish.h"
#include "model_loader.h"
#include <string>
#include <vector>

enum VisitorBehavior {
    VISITOR_WALKING = 0,
    VISITOR_OBSERVING,
    VISITOR_POINTING,
    VISITOR_PHOTO
};

// Initializes rigged human visitors inside the walkable aquarium tunnel.
void initVisitors();

// Updates visitor movement, state transitions, fish-looking, and tunnel/camera collision.
void updateVisitors(float dt, const std::vector<Fish>& fishSchool, float camX, float camZ);

// Pushes the walkthrough camera softly out of any visitor's personal space cylinder.
void resolveCameraVisitorCollision(float& camX, float& camZ);

// Renders all animated human visitors (call in the fog-free tunnel pass).
void drawVisitors();
