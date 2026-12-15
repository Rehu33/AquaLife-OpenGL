#pragma once

#include "model_loader.h"
#include <string>
#include <vector>

struct EnvironmentAssetInstance {
    const LoadedModel* model = nullptr;
    ModelTransform     transform;
    std::string        category;
    float              clearance = 1.0f;
    float              swayAmp   = 0.0f;
    bool               stylized  = false;
};

// Loads curated 3D environment models (rocks, coral, kelp, seaweed, seagrass)
// once via ModelManager and builds grounded reef clusters around the tunnel.
void initEnvironmentAssets();

// Renders all loaded external environment asset instances.
void drawEnvironmentAssets();

// Controls whether stylized Poly Pizza coral/seaweed/kelp models are rendered (off by default).
void setIncludeStylizedEnvironmentAssets(bool enabled);
bool getIncludeStylizedEnvironmentAssets();

// Returns read-only view of placed instances (for diagnostics/inspection).
const std::vector<EnvironmentAssetInstance>& getEnvironmentAssetInstances();
