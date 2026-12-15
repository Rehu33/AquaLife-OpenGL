#include "shader_pipeline.h"
#include "environment_assets.h"
#include "common.h"
#include "environment.h"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace {

std::vector<EnvironmentAssetInstance> g_instances;
bool g_includeStylized = false;

void addNormalizedInstance(const LoadedModel* model,
                           const std::string& category,
                           float x, float z,
                           float targetSize,
                           float rotY,
                           float rotX = 0.0f,
                           float rotZ = 0.0f,
                           float embedDepth = 0.06f,
                           float yStretch = 1.0f,
                           float tintR = 1.0f, float tintG = 1.0f, float tintB = 1.0f,
                           float swayAmp = 0.0f,
                           bool stylized = false) {
    if (!model || !model->valid) return;

    float dx = model->boundsMax.x - model->boundsMin.x;
    float dy = model->boundsMax.y - model->boundsMin.y;
    float dz = model->boundsMax.z - model->boundsMin.z;
    float refDim = std::max({ dx, dy, dz, 0.001f });
    float uniformScale = targetSize / refDim;

    float clearance = std::max(dx, dz) * uniformScale * 0.55f + 0.45f;
    if (isInsideTunnelFootprint(x, z, clearance)) {
        std::cerr << "[EnvAssets] Skipped '" << category << "' at (" << x << ", " << z
                  << ") to avoid tunnel obstruction.\n";
        return;
    }

    float halfW = OCEAN_WIDTH * 0.5f - 2.0f;
    float halfD = OCEAN_DEPTH * 0.5f - 2.0f;
    if (std::fabs(x) > halfW || std::fabs(z) > halfD) return;

    EnvironmentAssetInstance inst;
    inst.model = model;
    inst.category = category;
    inst.clearance = clearance;
    inst.swayAmp = swayAmp;
    inst.stylized = stylized;

    inst.transform.x = x;
    inst.transform.z = z;
    inst.transform.rotY = rotY;
    inst.transform.rotX = rotX;
    inst.transform.rotZ = rotZ;
    inst.transform.scaleX = uniformScale;
    inst.transform.scaleY = uniformScale * yStretch;
    inst.transform.scaleZ = uniformScale;
    float baseMinY = (std::fabs(rotZ) > 45.0f || std::fabs(rotX) > 45.0f)
        ? std::min({ model->boundsMin.y, model->boundsMin.x * 0.15f, -0.05f })
        : model->boundsMin.y;
    inst.transform.y = sandHeight(x, z) - baseMinY * inst.transform.scaleY - embedDepth;
    inst.transform.setTint(tintR, tintG, tintB);

    g_instances.push_back(inst);
}

} // namespace

void initEnvironmentAssets() {
    g_instances.clear();
    ModelManager& mm = getModelManager();

    // ---------------- 1. Photogrammetry Reef Rocks & Coral Gravel (Poly Haven CC0) ----------------
    const LoadedModel* boulderA = mm.loadModel(
        "assets/models/namaqualand_boulder_03/namaqualand_boulder_03_1k.gltf");
    const LoadedModel* boulderB = mm.loadModel(
        "assets/models/namaqualand_boulder_05/namaqualand_boulder_05_1k.gltf");
    const LoadedModel* boulderC = mm.loadModel(
        "assets/models/boulder_01/boulder_01_1k.gltf");
    const LoadedModel* rockMoss = mm.loadModel(
        "assets/models/rock_moss_set_01/rock_moss_set_01_1k.gltf");
    const LoadedModel* rock07 = mm.loadModel(
        "assets/models/rock_07/rock_07_1k.gltf");
    const LoadedModel* rock09 = mm.loadModel(
        "assets/models/rock_09/rock_09_1k.gltf");
    const LoadedModel* gravelSet = mm.loadModel(
        "assets/models/namaqualand_stones_01/namaqualand_stones_01_1k.gltf");

    // ---------------- 2. Real Photogrammetry Corals & Clam (Smithsonian Institution CC0) ----------------
    const LoadedModel* coralBrain = mm.loadModel(
        "assets/models/corals/diploria_labyrinthiformis.glb");
    const LoadedModel* coralElkhorn = mm.loadModel(
        "assets/models/corals/acropora_palmata.glb");
    const LoadedModel* coralTable = mm.loadModel(
        "assets/models/corals/acropora_valenciennesi.glb");
    const LoadedModel* coralMontipora = mm.loadModel(
        "assets/models/corals/montipora_bernardi.glb");
    const LoadedModel* coralLace = mm.loadModel(
        "assets/models/corals/stylaster_sanguineus.glb");
    const LoadedModel* clamGiant = mm.loadModel(
        "assets/models/corals/tridacna_squamosa.glb");

    // ---------------- 3. Realistic Coastal Flora & Maritime Props (Poly Haven CC0) ----------------
    const LoadedModel* seaFern = mm.loadModel(
        "assets/models/fern_02/fern_02_1k.gltf");
    const LoadedModel* tallGrass = mm.loadModel(
        "assets/models/grass_medium_02/grass_medium_02_1k.gltf");
    const LoadedModel* turfGrass = mm.loadModel(
        "assets/models/seagrass_bermuda/grass_bermuda_01_1k.gltf");
    const LoadedModel* barrelsProp = mm.loadModel(
        "assets/models/wooden_barrels_01/wooden_barrels_01_1k.gltf");

    // ---------------- 4. Legacy Stylized Fallbacks (hidden unless 'L' pressed) ----------------
    const LoadedModel* coralCC0 = mm.loadModel(
        "assets/models/coral_cc0/underwater_coral.glb");
    const LoadedModel* coralOrange = mm.loadModel(
        "assets/models/coral_orange/orange_coral.glb");
    const LoadedModel* coralPoly = mm.loadModel(
        "assets/models/coral_poly/reef_coral.glb");
    const LoadedModel* seaweedOld = mm.loadModel(
        "assets/models/seaweed_cc0/seaweed.glb");
    const LoadedModel* kelpOld = mm.loadModel(
        "assets/models/kelp_poly/kelp.glb");

    // =========================================================================
    // LEFT REEF ECOSYSTEM (x <= -6.2, clear of tunnel arch and walkway)
    // =========================================================================
    // L1: Hero Foreground Left Reef (directly visible in Preset 3)
    addNormalizedInstance(boulderA,       "rock",     -10.2f,  1.2f, 3.6f,  28.0f,  2.0f, -3.0f, 0.12f);
    addNormalizedInstance(rock07,         "rock",     -11.8f,  6.8f, 2.9f, 118.0f, -3.0f,  2.0f, 0.10f);
    addNormalizedInstance(gravelSet,      "gravel",    -7.4f,  3.5f, 3.2f,  42.0f,  0.0f,  0.0f, 0.05f);
    addNormalizedInstance(coralBrain,     "coral",     -7.2f,  2.2f, 1.45f, 25.0f, -6.0f,  4.0f, 0.10f, 0.92f, 0.92f, 0.88f, 0.56f);
    addNormalizedInstance(coralElkhorn,   "coral",     -8.6f,  4.4f, 2.15f, 52.0f,  4.0f, -3.0f, 0.62f, 1.05f, 0.98f, 0.78f, 0.52f);
    addNormalizedInstance(coralLace,      "coral",     -6.9f,  5.5f, 1.25f,-38.0f,  6.0f,  2.0f, 0.08f, 1.15f, 1.00f, 0.48f, 0.44f);
    addNormalizedInstance(clamGiant,      "prop",      -6.6f,  0.6f, 1.05f, 64.0f, -4.0f,  0.0f, 0.08f, 0.95f, 0.94f, 0.89f, 0.78f);
    addNormalizedInstance(tallGrass,      "seagrass",  -7.5f,  0.2f, 2.0f,  18.0f,  0.0f, 32.0f, 0.06f, 1.35f, 0.44f, 0.84f, 0.54f, 0.09f);
    addNormalizedInstance(tallGrass,      "seagrass",  -6.9f,  3.6f, 1.8f, 105.0f,  0.0f, 28.0f, 0.06f, 1.30f, 0.46f, 0.86f, 0.56f, 0.08f);
    addNormalizedInstance(seaFern,        "seafern",   -9.8f, -1.6f, 3.3f,  45.0f,  0.0f,  0.0f, 0.05f, 1.65f, 0.60f, 0.92f, 0.58f, 0.12f);
    addNormalizedInstance(seaFern,        "seafern",  -11.0f,  4.0f, 3.6f, 165.0f,  0.0f,  0.0f, 0.06f, 1.95f, 0.52f, 0.86f, 0.50f, 0.14f);

    // L2: Near Entrance Left Reef (visible on entering tunnel in Preset 1)
    addNormalizedInstance(rockMoss,       "rock",     -11.8f, 15.2f, 4.6f, 105.0f,  0.0f,  0.0f, 0.12f);
    addNormalizedInstance(boulderC,       "rock",      -9.4f, 12.8f, 2.8f, -42.0f, -3.0f,  2.0f, 0.10f);
    addNormalizedInstance(coralTable,     "coral",     -7.3f, 13.6f, 1.85f,115.0f, 76.0f, -2.0f, 0.18f, 1.00f, 0.95f, 0.72f, 0.58f);
    addNormalizedInstance(coralMontipora, "coral",     -8.8f, 16.4f, 1.50f,-65.0f,  0.0f,  0.0f, 0.08f, 1.00f, 0.86f, 0.62f, 0.78f);
    addNormalizedInstance(tallGrass,      "seagrass",  -7.6f, 11.4f, 2.1f,  95.0f,  0.0f, 34.0f, 0.06f, 1.30f, 0.46f, 0.84f, 0.54f, 0.09f);
    addNormalizedInstance(seaFern,        "seafern",  -10.2f, 17.8f, 3.8f,  72.0f,  0.0f,  0.0f, 0.05f, 1.85f, 0.58f, 0.90f, 0.56f, 0.13f);

    // L3: Mid-Far Left Reef Ridge & Kelp Stand
    addNormalizedInstance(boulderB,       "rock",     -10.6f,-10.2f, 3.4f, -55.0f,  3.0f,  4.0f, 0.10f);
    addNormalizedInstance(rock09,         "rock",     -13.2f, -6.4f, 3.5f,  84.0f, -2.0f,  3.0f, 0.12f);
    addNormalizedInstance(gravelSet,      "gravel",    -8.4f, -8.2f, 3.4f, 155.0f,  0.0f,  0.0f, 0.05f);
    addNormalizedInstance(coralBrain,     "coral",     -7.6f, -6.8f, 1.40f,-110.0f, 2.0f, -4.0f, 0.10f, 0.95f, 0.88f, 0.86f, 0.52f);
    addNormalizedInstance(coralElkhorn,   "coral",     -8.9f,-12.5f, 2.25f,  15.0f, 0.0f,  0.0f, 0.64f, 1.05f, 0.96f, 0.74f, 0.50f);
    addNormalizedInstance(seaFern,        "seafern",  -12.6f, -9.8f, 4.0f, -40.0f,  0.0f,  0.0f, 0.06f, 2.05f, 0.52f, 0.84f, 0.48f, 0.14f);
    addNormalizedInstance(tallGrass,      "seagrass",  -7.4f,-11.0f, 2.1f, 140.0f,  0.0f, 30.0f, 0.06f, 1.30f, 0.48f, 0.85f, 0.58f, 0.09f);

    // L4: Deep Outer Left Shelf
    addNormalizedInstance(rockMoss,       "rock",     -17.5f,  2.5f, 5.4f, 210.0f,  0.0f,  0.0f, 0.14f);
    addNormalizedInstance(boulderC,       "rock",     -16.2f, -4.2f, 4.2f, 192.0f, -2.0f,  5.0f, 0.12f);
    addNormalizedInstance(boulderA,       "rock",     -16.8f, 10.5f, 4.0f, -88.0f,  4.0f, -2.0f, 0.12f);
    addNormalizedInstance(seaFern,        "seafern",  -14.5f, -3.5f, 4.2f,  62.0f,  0.0f,  0.0f, 0.05f, 1.95f, 0.55f, 0.88f, 0.55f, 0.14f);
    addNormalizedInstance(seaFern,        "seafern",  -15.2f,  7.5f, 4.4f, 128.0f,  0.0f,  0.0f, 0.06f, 2.05f, 0.52f, 0.84f, 0.48f, 0.15f);

    // =========================================================================
    // RIGHT REEF ECOSYSTEM & MARITIME PROPS (x >= +6.2)
    // =========================================================================
    // R1: Hero Foreground Right Reef (directly visible in Preset 4)
    addNormalizedInstance(boulderC,       "rock",       9.8f,  3.2f, 3.2f, -72.0f,  2.0f,  3.0f, 0.10f);
    addNormalizedInstance(rock09,         "rock",       8.4f,  6.5f, 2.6f,  38.0f, -2.0f,  4.0f, 0.09f);
    addNormalizedInstance(gravelSet,      "gravel",     7.2f,  2.5f, 3.0f, -85.0f,  0.0f,  0.0f, 0.05f);
    addNormalizedInstance(coralTable,     "coral",      7.3f,  4.2f, 1.85f,-25.0f, 76.0f, -3.0f, 0.18f, 1.00f, 0.96f, 0.76f, 0.58f);
    addNormalizedInstance(coralMontipora, "coral",      6.8f,  7.2f, 1.45f, 82.0f,  0.0f,  0.0f, 0.08f, 1.00f, 0.88f, 0.64f, 0.78f);
    addNormalizedInstance(coralLace,      "coral",      8.2f,  1.2f, 1.25f,120.0f,  0.0f,  0.0f, 0.08f, 1.15f, 1.00f, 0.45f, 0.42f);
    addNormalizedInstance(barrelsProp,    "prop",       9.8f,  8.6f, 3.9f, -48.0f,  5.0f, -6.0f, 0.14f, 1.00f, 0.86f, 0.88f, 0.86f);
    addNormalizedInstance(tallGrass,      "seagrass",   6.9f,  0.8f, 1.9f, -68.0f,  0.0f, 32.0f, 0.06f, 1.30f, 0.46f, 0.86f, 0.56f, 0.09f);
    addNormalizedInstance(seaFern,        "seafern",    9.6f,  0.2f, 3.2f,  55.0f,  0.0f,  0.0f, 0.05f, 1.65f, 0.58f, 0.90f, 0.56f, 0.12f);
    addNormalizedInstance(seaFern,        "seafern",   11.2f,  5.0f, 3.6f, -35.0f,  0.0f,  0.0f, 0.06f, 1.95f, 0.54f, 0.86f, 0.50f, 0.14f);

    // R2: Near Entrance Right Reef (Preset 1 right side)
    addNormalizedInstance(boulderB,       "rock",      11.0f, 16.8f, 3.5f, 145.0f, -3.0f, -2.0f, 0.10f);
    addNormalizedInstance(rock07,         "rock",       9.2f, 13.5f, 2.6f, -32.0f,  2.0f, -4.0f, 0.09f);
    addNormalizedInstance(coralBrain,     "coral",      7.2f, 14.8f, 1.45f, 45.0f,  0.0f,  0.0f, 0.10f, 0.95f, 0.92f, 0.88f, 0.55f);
    addNormalizedInstance(clamGiant,      "prop",       6.8f, 12.2f, 1.00f,-115.0f, 0.0f,  0.0f, 0.08f, 0.95f, 0.94f, 0.88f, 0.76f);
    addNormalizedInstance(tallGrass,      "seagrass",   7.8f, 16.8f, 2.0f,  35.0f,  0.0f, 30.0f, 0.06f, 1.30f, 0.50f, 0.88f, 0.58f, 0.09f);
    addNormalizedInstance(seaFern,        "seafern",   10.4f, 17.5f, 3.8f,  12.0f,  0.0f,  0.0f, 0.06f, 1.90f, 0.54f, 0.86f, 0.52f, 0.13f);

    // R3: Mid-Far Right Reef Ridge
    addNormalizedInstance(rockMoss,       "rock",      11.6f,-10.8f, 4.8f, -15.0f,  0.0f,  0.0f, 0.12f);
    addNormalizedInstance(boulderA,       "rock",       8.8f,-11.5f, 3.1f, 110.0f,  3.0f, -4.0f, 0.10f);
    addNormalizedInstance(coralElkhorn,   "coral",      7.4f, -8.8f, 2.10f,-130.0f, 0.0f,  0.0f, 0.62f, 1.05f, 0.96f, 0.75f, 0.52f);
    addNormalizedInstance(coralMontipora, "coral",      9.5f, -7.2f, 1.55f,  42.0f, 0.0f,  0.0f, 0.08f, 1.00f, 0.85f, 0.62f, 0.76f);
    addNormalizedInstance(seaFern,        "seafern",   11.2f,-13.0f, 4.0f, 195.0f,  0.0f,  0.0f, 0.06f, 2.00f, 0.54f, 0.86f, 0.50f, 0.14f);
    addNormalizedInstance(seaFern,        "seafern",    7.5f,-12.2f, 3.3f, -30.0f,  0.0f,  0.0f, 0.05f, 1.70f, 0.58f, 0.90f, 0.56f, 0.12f);

    // R4: Deep Outer Right Reef Shelf
    addNormalizedInstance(boulderC,       "rock",      16.2f, -2.5f, 4.4f, -18.0f,  2.0f,  3.0f, 0.12f);
    addNormalizedInstance(rock07,         "rock",      16.5f,  4.5f, 3.6f,  95.0f, -3.0f,  2.0f, 0.11f);
    addNormalizedInstance(gravelSet,      "gravel",    14.2f,  6.0f, 3.5f,  65.0f,  0.0f,  0.0f, 0.05f);
    addNormalizedInstance(seaFern,        "seafern",   15.8f, 11.8f, 4.2f, -75.0f,  0.0f,  0.0f, 0.06f, 2.00f, 0.54f, 0.86f, 0.50f, 0.14f);
    addNormalizedInstance(turfGrass,      "seagrass",   6.5f, -3.5f, 2.1f,  15.0f,  0.0f,  0.0f, 0.02f, 2.40f, 0.65f, 0.92f, 0.58f, 0.07f);

    // ---------------- Far Portal Reef Accents (|z| > 25) ----------------
    addNormalizedInstance(boulderB,       "rock",      -2.6f,-27.2f, 3.4f,  40.0f,  0.0f,  0.0f, 0.10f);
    addNormalizedInstance(coralBrain,     "coral",      2.0f,-26.6f, 1.50f,130.0f,  0.0f,  0.0f, 0.08f, 0.95f, 0.90f, 0.86f, 0.54f);
    addNormalizedInstance(seaFern,        "seafern",    4.6f,-27.8f, 3.6f,  15.0f,  0.0f,  0.0f, 0.05f, 1.55f, 0.58f, 0.90f, 0.56f, 0.13f);

    // ---------------- Legacy Stylized Fallbacks (hidden unless 'L' pressed) ----------------
    addNormalizedInstance(coralOrange,    "coral_stylized",   -6.4f,  2.5f, 1.6f,  48.0f, 0,0, 0.04f, 1.0f, 1,1,1, 0.0f, true);
    addNormalizedInstance(coralCC0,       "coral_stylized",   -6.9f, 13.5f, 1.9f, -35.0f, 0,0, 0.05f, 1.0f, 1,1,1, 0.0f, true);
    addNormalizedInstance(coralPoly,      "coral_stylized",    6.8f,  3.5f, 1.7f, -22.0f, 0,0, 0.05f, 1.0f, 1,1,1, 0.0f, true);
    addNormalizedInstance(seaweedOld,     "seaweed_stylized", -9.6f, 15.2f, 2.9f,  80.0f, 0,0, 0.04f, 1.0f, 1,1,1, 0.0f, true);
    addNormalizedInstance(kelpOld,        "kelp_stylized",    -8.9f,  0.2f, 3.6f,  25.0f, 0,0, 0.05f, 1.1f, 1,1,1, 0.0f, true);

    std::cout << "[EnvAssets] Placed " << g_instances.size()
              << " external environment asset instances.\n";
}

void setIncludeStylizedEnvironmentAssets(bool enabled) {
    g_includeStylized = enabled;
}

bool getIncludeStylizedEnvironmentAssets() {
    return g_includeStylized;
}

void drawEnvironmentAssets() {
    ModelManager& mm = getModelManager();
    bool useShader = beginUnderwaterShader(true, 1.35f, 0.72f, 0.22f);
    for (const EnvironmentAssetInstance& inst : g_instances) {
        if (!g_includeStylized && inst.stylized) continue;
        if (useShader) {
            if (inst.swayAmp > 0.0001f && inst.model) {
                float spanX = (inst.model->boundsMax.x - inst.model->boundsMin.x) * inst.transform.scaleX;
                float spanY = (inst.model->boundsMax.y - inst.model->boundsMin.y) * inst.transform.scaleY;
                float approxH = std::max(spanY, (std::fabs(inst.transform.rotZ) > 45.0f) ? spanX : 0.4f);
                setUnderwaterSway(inst.swayAmp, sandHeight(inst.transform.x, inst.transform.z), approxH);
            } else {
                setUnderwaterSway(0.0f, 0.0f, 1.0f);
            }
        }
        mm.drawModel(inst.model, inst.transform);
    }
    if (useShader) {
        endShader();
    }
}

const std::vector<EnvironmentAssetInstance>& getEnvironmentAssetInstances() {
    return g_instances;
}
