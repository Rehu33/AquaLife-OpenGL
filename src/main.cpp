#include "shader_pipeline.h"
#include <GL/freeglut.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

#include "common.h"
#include "decor.h"
#include "environment.h"
#include "environment_assets.h"
#include "fish.h"
#include "model_loader.h"
#include "particles.h"
#include "tunnel.h"
#include "visitors.h"
#include "water.h"

namespace {

enum CameraMode {
    MODE_WALKTHROUGH = 0,
    MODE_OVERVIEW    = 1
};

// ---------- Camera & viewport state ----------
CameraMode camMode = MODE_WALKTHROUGH;

// Walkthrough (inside tunnel) state
float walkX     = 0.0f;
float walkY     = TUNNEL_EYE_HEIGHT;
float walkZ     = 19.0f;
float walkYaw   = 0.0f;   // 0 deg looks along -Z down the tunnel
float walkPitch = 8.0f;   // slight upward tilt toward arch & overhead fish
float walkFov   = 52.0f;

// Exterior / Overview spherical orbit state
const float MIN_ORBIT_DIST = 14.0f;
const float MAX_ORBIT_DIST = 58.0f;
const float MIN_ORBIT_AX   =  4.0f;
const float MAX_ORBIT_AX   = 78.0f;
float orbitAngleX   = 24.0f;
float orbitAngleY   = 36.0f;
float orbitDistance = 38.0f;
float orbitFov      = 45.0f;

// Smooth preset transition state
struct CamPreset {
    CameraMode mode;
    float x, y, z;
    float yawOrAy;
    float pitchOrAx;
    float dist;
};

const CamPreset PRESETS[7] = {
    { MODE_WALKTHROUGH,  0.0f, TUNNEL_EYE_HEIGHT, 19.0f,   0.0f,  8.0f, 0.0f }, // 1 Tunnel entrance
    { MODE_WALKTHROUGH,  0.0f, TUNNEL_EYE_HEIGHT,  0.0f,   0.0f, 36.0f, 0.0f }, // 2 Tunnel center look-up
    { MODE_WALKTHROUGH, -2.4f, TUNNEL_EYE_HEIGHT,  4.0f, -72.0f,  4.0f, 0.0f }, // 3 Left coral reef
    { MODE_WALKTHROUGH,  2.4f, TUNNEL_EYE_HEIGHT,  6.0f,  72.0f,  2.0f, 0.0f }, // 4 Right shipwreck
    { MODE_OVERVIEW,     0.0f, 3.0f,               0.0f,  38.0f, 24.0f, 38.0f}, // 5 Oceanarium 3/4 view
    { MODE_OVERVIEW,     0.0f, 3.0f,               0.0f,   0.0f, 64.0f, 48.0f}, // 6 High aerial overview
    { MODE_OVERVIEW,     0.0f, 3.0f,               0.0f,   0.0f, 12.0f, 34.0f}  // 7 Front portal exterior
};

bool      presetActive = false;
CamPreset activePreset = PRESETS[0];

int   winWidth  = 1280;
int   winHeight = 768;
int   lastTime  = 0;
int   startTime = 0;
long long totalFramesRendered = 0;
int   lastMouseX = 0;
int   lastMouseY = 0;
bool  isDraggingCamera          = false;
bool  showHelpOverlay           = true;
bool  useLegacyProceduralAssets = false;

// Smooth key tracking for walkthrough & orbit
bool keyDown[256]   = { false };
bool specialUp      = false;
bool specialDown    = false;
bool specialLeft    = false;
bool specialRight   = false;

std::vector<Fish> schoolOfFish;

void initExternalAssets() {
    initEnvironmentAssets();
}

float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(v, hi));
}

float mixAngleDeg(float fromDeg, float toDeg, float t) {
    float diff = toDeg - fromDeg;
    while (diff >  180.0f) diff -= 360.0f;
    while (diff < -180.0f) diff += 360.0f;
    return fromDeg + diff * t;
}

void updateProjection() {
    float fov = (camMode == MODE_WALKTHROUGH) ? walkFov : orbitFov;
    float aspect = static_cast<float>(winWidth) / static_cast<float>(std::max(winHeight, 1));
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(fov, aspect, 0.25f, 145.0f);
    glMatrixMode(GL_MODELVIEW);
}

void applyPreset(int index) {
    activePreset = PRESETS[index];
    camMode = activePreset.mode;
    presetActive = true;
    updateProjection();
}

void resetActiveCamera() {
    presetActive = false;
    if (camMode == MODE_WALKTHROUGH) {
        walkX     = 0.0f;
        walkY     = TUNNEL_EYE_HEIGHT;
        walkZ     = 19.0f;
        walkYaw   = 0.0f;
        walkPitch = 8.0f;
        walkFov   = 52.0f;
    } else {
        orbitAngleX   = 24.0f;
        orbitAngleY   = 36.0f;
        orbitDistance = 38.0f;
        orbitFov      = 45.0f;
    }
    updateProjection();
}

void clampWalkthroughBounds() {
    walkX = clampf(walkX, -TUNNEL_WALK_MAX_X, TUNNEL_WALK_MAX_X);
    walkZ = clampf(walkZ, -TUNNEL_HALF_LEN + 0.8f, TUNNEL_HALF_LEN - 0.8f);
    resolveCameraVisitorCollision(walkX, walkZ);
    walkX = clampf(walkX, -TUNNEL_WALK_MAX_X, TUNNEL_WALK_MAX_X);
    walkZ = clampf(walkZ, -TUNNEL_HALF_LEN + 0.8f, TUNNEL_HALF_LEN - 0.8f);
    walkY = TUNNEL_EYE_HEIGHT;
    walkPitch = clampf(walkPitch, -65.0f, 80.0f);
}

void computeCameraPose(float& outX, float& outY, float& outZ,
                       float& lookX, float& lookY, float& lookZ) {
    if (camMode == MODE_WALKTHROUGH) {
        float yr = walkYaw   * static_cast<float>(M_PI) / 180.0f;
        float pr = walkPitch * static_cast<float>(M_PI) / 180.0f;
        float cp = std::cos(pr);
        outX  = walkX;
        outY  = walkY;
        outZ  = walkZ;
        lookX = outX + cp * std::sin(yr);
        lookY = outY + std::sin(pr);
        lookZ = outZ - cp * std::cos(yr);
    } else {
        float ax = orbitAngleX * static_cast<float>(M_PI) / 180.0f;
        float ay = orbitAngleY * static_cast<float>(M_PI) / 180.0f;
        const float targetY = 3.0f;
        outX  = AQ_X + orbitDistance * std::cos(ax) * std::sin(ay);
        outY  = std::max(-1.0f, targetY + orbitDistance * std::sin(ax));
        outZ  = AQ_Z + orbitDistance * std::cos(ax) * std::cos(ay);
        lookX = AQ_X;
        lookY = targetY;
        lookZ = AQ_Z;
    }
}

void initFish() {
    schoolOfFish.clear();

    // Left reef flank
    schoolOfFish.push_back(Fish(-8.5f,  2.8f, -10.0f, 0.65f, speciesClownfish()));
    schoolOfFish.push_back(Fish(-9.5f,  2.2f,  -8.5f, 0.48f, speciesClownfish()));
    schoolOfFish.push_back(Fish(-7.5f,  3.5f,   4.0f, 0.55f, speciesPurpleFairy()));
    schoolOfFish.push_back(Fish(-11.0f, 4.2f,  12.0f, 0.72f, speciesRedLine()));
    schoolOfFish.push_back(Fish(-14.0f, 5.2f,  -2.0f, 0.80f, speciesBlueStriped()));

    // Right reef flank
    schoolOfFish.push_back(Fish( 8.5f,  3.0f,  -7.0f, 0.62f, speciesBlueDamsel()));
    schoolOfFish.push_back(Fish(10.5f,  4.5f,   1.5f, 0.75f, speciesYellowTang()));
    schoolOfFish.push_back(Fish( 7.8f,  2.4f,   9.5f, 0.58f, speciesClownfish()));
    schoolOfFish.push_back(Fish(12.5f,  5.0f,  14.0f, 0.78f, speciesTallStriped()));
    schoolOfFish.push_back(Fish(14.0f,  3.8f, -15.0f, 0.70f, speciesRedBack()));

    // Upper pelagic zone arching over the curved glass tunnel
    schoolOfFish.push_back(Fish(-4.0f,  8.5f,  -5.0f, 0.90f, speciesBlueTang()));
    schoolOfFish.push_back(Fish( 3.5f,  9.8f,   3.0f, 0.85f, speciesMoorishIdol()));
    schoolOfFish.push_back(Fish( 0.5f, 11.2f, -12.0f, 0.75f, speciesBlackWhiteStriped()));
    schoolOfFish.push_back(Fish(-6.0f, 10.4f,  11.0f, 0.82f, speciesBlueYellowTail()));
    schoolOfFish.push_back(Fish( 6.5f,  7.8f,  -2.0f, 0.70f, speciesGoldfish()));
    schoolOfFish.push_back(Fish( 1.5f,  8.0f,  15.0f, 0.68f, speciesYellow()));
}

void initGL() {
    glClearColor(0.03f, 0.14f, 0.28f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_NORMALIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glShadeModel(GL_SMOOTH);

    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHT1);

    // GL_LIGHT0: overhead sunlight/moonlight above ocean surface
    GLfloat light0Amb[]  = { 0.30f, 0.42f, 0.54f, 1.0f };
    GLfloat light0Dif[]  = { 1.00f, 1.00f, 1.00f, 1.0f };
    GLfloat light0Spec[] = { 0.95f, 0.98f, 1.00f, 1.0f };
    glLightfv(GL_LIGHT0, GL_AMBIENT, light0Amb);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, light0Dif);
    glLightfv(GL_LIGHT0, GL_SPECULAR, light0Spec);

    // GL_LIGHT1: soft warm tunnel interior accent light
    GLfloat light1Amb[]  = { 0.10f, 0.10f, 0.11f, 1.0f };
    GLfloat light1Dif[]  = { 0.75f, 0.78f, 0.82f, 1.0f };
    GLfloat light1Spec[] = { 0.45f, 0.48f, 0.52f, 1.0f };
    glLightfv(GL_LIGHT1, GL_AMBIENT, light1Amb);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, light1Dif);
    glLightfv(GL_LIGHT1, GL_SPECULAR, light1Spec);
    glLightf(GL_LIGHT1, GL_CONSTANT_ATTENUATION, 0.85f);
    glLightf(GL_LIGHT1, GL_LINEAR_ATTENUATION, 0.035f);

    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_TRUE);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE);

    // Exponential underwater fog (explicitly disabled inside tunnel draws)
    glEnable(GL_FOG);
    GLfloat fogColor[] = { 0.03f, 0.14f, 0.28f, 1.0f };
    glFogfv(GL_FOG_COLOR, fogColor);
    glFogf(GL_FOG_MODE, GL_EXP2);
    glFogf(GL_FOG_DENSITY, 0.020f);
}

void drawBitmapText(float x, float y, const char* text) {
    glRasterPos2f(x, y);
    for (const char* p = text; *p; ++p) {
        glutBitmapCharacter(GLUT_BITMAP_HELVETICA_12, *p);
    }
}

void drawControlsOverlay() {
    if (!showHelpOverlay) return;

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0.0, static_cast<double>(winWidth), 0.0, static_cast<double>(winHeight));

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    const float pad = 12.0f;
    const float boxW = 425.0f;
    const float boxH = 166.0f;
    const float x0 = pad;
    const float y0 = static_cast<float>(winHeight) - pad - boxH;

    glColor4f(0.02f, 0.06f, 0.12f, 0.62f);
    glBegin(GL_QUADS);
    glVertex2f(x0, y0);
    glVertex2f(x0 + boxW, y0);
    glVertex2f(x0 + boxW, y0 + boxH);
    glVertex2f(x0, y0 + boxH);
    glEnd();

    glColor4f(0.35f, 0.78f, 0.95f, 0.75f);
    glLineWidth(1.0f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x0, y0);
    glVertex2f(x0 + boxW, y0);
    glVertex2f(x0 + boxW, y0 + boxH);
    glVertex2f(x0, y0 + boxH);
    glEnd();

    char line1[128];
    std::snprintf(line1, sizeof(line1),
                  "AquaLife Oceanarium | Mode: %s | %s%s",
                  (camMode == MODE_WALKTHROUGH) ? "Tunnel Walkthrough" : "Exterior Overview",
                  isNight ? "Night" : "Day",
                  isPaused ? " [PAUSED]" : "");

    glColor3f(0.55f, 0.92f, 1.0f);
    drawBitmapText(x0 + 10.0f, y0 + boxH - 20.0f, line1);

    glColor3f(0.90f, 0.94f, 0.98f);
    drawBitmapText(x0 + 10.0f, y0 + boxH - 42.0f, "V: Switch Walkthrough / Overview   |   R: Reset Camera");
    drawBitmapText(x0 + 10.0f, y0 + boxH - 60.0f, "W/S/A/D: Walk or Orbit   |   Arrows / Drag: Look or Orbit");
    drawBitmapText(x0 + 10.0f, y0 + boxH - 78.0f, "Wheel or +/-: FOV Zoom (Walk) / Dolly (Overview)");
    drawBitmapText(x0 + 10.0f, y0 + boxH - 96.0f, "1-4: Tunnel Views   |   5-7: Oceanarium Overviews");
    drawBitmapText(x0 + 10.0f, y0 + boxH - 114.0f, "N: Day/Night   |   Space: Pause   |   H: Hide Help   |   Esc: Exit");
    drawBitmapText(x0 + 10.0f, y0 + boxH - 132.0f, "G: Toggle GLSL Shaders   |   L: Toggle Legacy Procedural/Stylized");

    char posLine[128];
    if (camMode == MODE_WALKTHROUGH) {
        std::snprintf(posLine, sizeof(posLine),
                      "Pos: (%.1f, %.2f, %.1f)  FOV: %.0f deg  |  GLSL: %s",
                      walkX, walkY, walkZ, walkFov,
                      areShadersReady() ? "ON" : "OFF");
    } else {
        std::snprintf(posLine, sizeof(posLine),
                      "Orbit Dist: %.1f  Pitch: %.0f deg  Yaw: %.0f deg  |  GLSL: %s",
                      orbitDistance, orbitAngleX, orbitAngleY,
                      areShadersReady() ? "ON" : "OFF");
    }
    glColor3f(0.68f, 0.85f, 0.95f);
    drawBitmapText(x0 + 10.0f, y0 + boxH - 152.0f, posLine);

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
}

void display() {
    // Deep ocean background and underwater fog color blend cleanly by dayFactor
    GLfloat bg[4] = {
        mixf(0.01f, 0.03f, dayFactor),
        mixf(0.03f, 0.14f, dayFactor),
        mixf(0.08f, 0.28f, dayFactor),
        1.0f
    };
    glClearColor(bg[0], bg[1], bg[2], bg[3]);
    glFogfv(GL_FOG_COLOR, bg);

    GLfloat amb0[4] = {
        mixf(0.12f, 0.30f, dayFactor),
        mixf(0.18f, 0.42f, dayFactor),
        mixf(0.28f, 0.54f, dayFactor),
        1.0f
    };
    GLfloat dif0[4] = {
        mixf(0.38f, 1.00f, dayFactor),
        mixf(0.48f, 1.00f, dayFactor),
        mixf(0.68f, 1.00f, dayFactor),
        1.0f
    };
    GLfloat spec0[4] = {
        mixf(0.25f, 0.95f, dayFactor),
        mixf(0.30f, 0.98f, dayFactor),
        mixf(0.45f, 1.00f, dayFactor),
        1.0f
    };
    glLightfv(GL_LIGHT0, GL_AMBIENT, amb0);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif0);
    glLightfv(GL_LIGHT0, GL_SPECULAR, spec0);

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glLoadIdentity();

    float camX, camY, camZ, lookX, lookY, lookZ;
    computeCameraPose(camX, camY, camZ, lookX, lookY, lookZ);
    gluLookAt(camX, camY, camZ, lookX, lookY, lookZ, 0.0, 1.0, 0.0);

    // Populate per-frame GLSL shader state cleanly from active camera & day/night blend
    {
        ShaderFrameParams frame;
        frame.timeSec    = globalTime;
        frame.dayFactor  = dayFactor;
        frame.waterLevel = OCEAN_WATER_LEVEL;
        frame.camX       = camX;
        frame.camY       = camY;
        frame.camZ       = camZ;
        frame.fogColor[0] = bg[0];
        frame.fogColor[1] = bg[1];
        frame.fogColor[2] = bg[2];
        const float sLen = std::sqrt(0.25f * 0.25f + 1.0f * 1.0f + 0.20f * 0.20f);
        frame.sunDir[0] = 0.25f / sLen;
        frame.sunDir[1] = 1.00f / sLen;
        frame.sunDir[2] = 0.20f / sLen;
        frame.sunColor[0] = mixf(0.32f, 0.96f, dayFactor);
        frame.sunColor[1] = mixf(0.46f, 1.00f, dayFactor);
        frame.sunColor[2] = mixf(0.72f, 0.98f, dayFactor);
        frame.skyAmbient[0] = mixf(0.08f, 0.22f, dayFactor);
        frame.skyAmbient[1] = mixf(0.16f, 0.46f, dayFactor);
        frame.skyAmbient[2] = mixf(0.30f, 0.62f, dayFactor);
        frame.groundAmbient[0] = mixf(0.03f, 0.09f, dayFactor);
        frame.groundAmbient[1] = mixf(0.06f, 0.16f, dayFactor);
        frame.groundAmbient[2] = mixf(0.12f, 0.20f, dayFactor);
        glGetFloatv(GL_MODELVIEW_MATRIX, frame.viewMat16);
        computeViewInverseMatrix(frame.viewMat16, frame.viewInvMat16);
        setShaderFrameParams(frame);
    }

    // Position lights in world coordinates
    GLfloat light0Pos[] = { AQ_X, OCEAN_WATER_LEVEL + 14.0f, AQ_Z, 1.0f };
    glLightfv(GL_LIGHT0, GL_POSITION, light0Pos);

    GLfloat light1Pos[] = { 0.0f, 4.2f, (camMode == MODE_WALKTHROUGH) ? walkZ : 0.0f, 1.0f };
    glLightfv(GL_LIGHT1, GL_POSITION, light1Pos);

    // 1) Opaque underwater oceanarium environment (with underwater fog active)
    glEnable(GL_FOG);
    glDisable(GL_LIGHT1); // keep interior tunnel light inside the tunnel
    glDepthMask(GL_TRUE);

    drawOceanariumBackdrop();
    drawSandBottom();
    if (useLegacyProceduralAssets) {
        drawRocks();
        drawDecor();
    }
    drawEnvironmentAssets();
    if (useLegacyProceduralAssets) {
        drawPlants();
    }
    for (auto& fish : schoolOfFish) fish.draw();

    // 2) Opaque tunnel walkway, curbs, ribs, handrails & portals + visitors (fog disabled inside)
    glEnable(GL_LIGHT1);
    drawTunnelStructure();
    drawVisitors();

    // 3) Underwater transparent effects (depth writes off, underwater fog active)
    glDisable(GL_LIGHT1);
    glEnable(GL_FOG);
    glDepthMask(GL_FALSE);

    drawBubbles();
    drawWaterSurface();
    drawLightRays();
    drawParticles();

    // 4) Back-to-front sorted curved transparent tunnel glass (fog disabled inside)
    glEnable(GL_LIGHT1);
    drawTunnelGlass(camX, camY, camZ);

    // 5) Restore depth writes and render optional HUD controls overlay
    glDepthMask(GL_TRUE);
    drawControlsOverlay();

    ++totalFramesRendered;
    glutSwapBuffers();
}

void update(int) {
    int currentTime = glutGet(GLUT_ELAPSED_TIME);
    float dt = std::min((currentTime - lastTime) / 1000.0f, 0.05f);
    lastTime = currentTime;

    // Smooth day/night transition
    float dayTarget = isNight ? 0.0f : 1.0f;
    dayFactor = mixf(dayFactor, dayTarget, std::min(1.5f * dt, 1.0f));

    // Smooth camera preset interpolation
    if (presetActive) {
        float k = std::min(4.5f * dt, 1.0f);
        if (camMode == MODE_WALKTHROUGH) {
            walkX     = mixf(walkX,     activePreset.x,         k);
            walkY     = mixf(walkY,     activePreset.y,         k);
            walkZ     = mixf(walkZ,     activePreset.z,         k);
            walkYaw   = mixAngleDeg(walkYaw, activePreset.yawOrAy, k);
            walkPitch = mixf(walkPitch, activePreset.pitchOrAx, k);
            clampWalkthroughBounds();
        } else {
            orbitAngleX   = mixf(orbitAngleX, activePreset.pitchOrAx, k);
            orbitAngleY   = mixAngleDeg(orbitAngleY, activePreset.yawOrAy, k);
            orbitDistance = mixf(orbitDistance, activePreset.dist, k);
        }
    }

    // Continuous smooth keyboard navigation
    if (camMode == MODE_WALKTHROUGH) {
        const float walkSpeed = 6.5f;
        const float lookSpeed = 72.0f;
        float yr = walkYaw * static_cast<float>(M_PI) / 180.0f;
        float fwdX =  std::sin(yr);
        float fwdZ = -std::cos(yr);
        float rightX = std::cos(yr);
        float rightZ = std::sin(yr);

        bool moved = false;
        if (keyDown['w'] || specialUp) {
            walkX += fwdX * walkSpeed * dt;
            walkZ += fwdZ * walkSpeed * dt;
            moved = true;
        }
        if (keyDown['s'] || specialDown) {
            walkX -= fwdX * walkSpeed * dt;
            walkZ -= fwdZ * walkSpeed * dt;
            moved = true;
        }
        if (keyDown['a']) {
            walkX -= rightX * walkSpeed * dt;
            walkZ -= rightZ * walkSpeed * dt;
            moved = true;
        }
        if (keyDown['d']) {
            walkX += rightX * walkSpeed * dt;
            walkZ += rightZ * walkSpeed * dt;
            moved = true;
        }
        if (specialLeft)  { walkYaw   -= lookSpeed * dt; moved = true; }
        if (specialRight) { walkYaw   += lookSpeed * dt; moved = true; }

        if (moved) {
            presetActive = false;
            clampWalkthroughBounds();
        }
    } else {
        const float orbitSpeed = 65.0f;
        bool moved = false;
        if (keyDown['w'] || specialUp) {
            orbitAngleX = clampf(orbitAngleX + orbitSpeed * dt, MIN_ORBIT_AX, MAX_ORBIT_AX);
            moved = true;
        }
        if (keyDown['s'] || specialDown) {
            orbitAngleX = clampf(orbitAngleX - orbitSpeed * dt, MIN_ORBIT_AX, MAX_ORBIT_AX);
            moved = true;
        }
        if (keyDown['a'] || specialLeft)  { orbitAngleY -= orbitSpeed * dt; moved = true; }
        if (keyDown['d'] || specialRight) { orbitAngleY += orbitSpeed * dt; moved = true; }
        if (moved) presetActive = false;
    }

    if (!isPaused) {
        globalTime += dt;
        for (auto& fish : schoolOfFish) fish.update(dt);
        updateBubbles(dt);
        updateParticles(dt);
        updateVisitors(dt, schoolOfFish, walkX, walkZ);
        if (camMode == MODE_WALKTHROUGH) {
            clampWalkthroughBounds();
        }
    }

    glutPostRedisplay();
    glutTimerFunc(16, update, 0);
}

void keyboard(unsigned char key, int, int) {
    unsigned char lower = static_cast<unsigned char>(std::tolower(key));
    keyDown[lower] = true;

    switch (lower) {
        case 27: glutLeaveMainLoop(); break;
        case ' ': isPaused = !isPaused; break;
        case 'n': isNight = !isNight; break;
        case 'h': showHelpOverlay = !showHelpOverlay; break;
        case 'g':
            setShaderRenderingEnabled(!isShaderRenderingEnabled());
            break;
        case 'l':
            useLegacyProceduralAssets = !useLegacyProceduralAssets;
            setIncludeStylizedEnvironmentAssets(useLegacyProceduralAssets);
            break;
        case 'v':
            presetActive = false;
            camMode = (camMode == MODE_WALKTHROUGH) ? MODE_OVERVIEW : MODE_WALKTHROUGH;
            updateProjection();
            break;
        case 'r':
            resetActiveCamera();
            break;
        case '=': case '+':
            presetActive = false;
            if (camMode == MODE_WALKTHROUGH) {
                walkFov = std::max(walkFov - 2.5f, 26.0f);
                updateProjection();
            } else {
                orbitDistance = std::max(orbitDistance - 2.0f, MIN_ORBIT_DIST);
            }
            break;
        case '-': case '_':
            presetActive = false;
            if (camMode == MODE_WALKTHROUGH) {
                walkFov = std::min(walkFov + 2.5f, 68.0f);
                updateProjection();
            } else {
                orbitDistance = std::min(orbitDistance + 2.0f, MAX_ORBIT_DIST);
            }
            break;
        case '1': applyPreset(0); break;
        case '2': applyPreset(1); break;
        case '3': applyPreset(2); break;
        case '4': applyPreset(3); break;
        case '5': applyPreset(4); break;
        case '6': applyPreset(5); break;
        case '7': applyPreset(6); break;
    }
}

void keyboardUp(unsigned char key, int, int) {
    unsigned char lower = static_cast<unsigned char>(std::tolower(key));
    keyDown[lower] = false;
}

void specialKeys(int key, int, int) {
    switch (key) {
        case GLUT_KEY_UP:    specialUp    = true; break;
        case GLUT_KEY_DOWN:  specialDown  = true; break;
        case GLUT_KEY_LEFT:  specialLeft  = true; break;
        case GLUT_KEY_RIGHT: specialRight = true; break;
    }
}

void specialKeysUp(int key, int, int) {
    switch (key) {
        case GLUT_KEY_UP:    specialUp    = false; break;
        case GLUT_KEY_DOWN:  specialDown  = false; break;
        case GLUT_KEY_LEFT:  specialLeft  = false; break;
        case GLUT_KEY_RIGHT: specialRight = false; break;
    }
}

void mouseButton(int button, int state, int x, int y) {
    if (button == GLUT_LEFT_BUTTON) {
        isDraggingCamera = (state == GLUT_DOWN);
        lastMouseX = x;
        lastMouseY = y;
        if (state == GLUT_DOWN) presetActive = false;
    }
}

void mouseWheel(int wheel, int direction, int x, int y) {
    (void)wheel; (void)x; (void)y;
    presetActive = false;
    if (camMode == MODE_WALKTHROUGH) {
        if (direction > 0) walkFov = std::max(walkFov - 2.5f, 26.0f);
        else               walkFov = std::min(walkFov + 2.5f, 68.0f);
        updateProjection();
    } else {
        if (direction > 0) orbitDistance = std::max(orbitDistance - 2.0f, MIN_ORBIT_DIST);
        else               orbitDistance = std::min(orbitDistance + 2.0f, MAX_ORBIT_DIST);
    }
}

void mouseMotion(int x, int y) {
    if (!isDraggingCamera) return;

    int dx = x - lastMouseX;
    int dy = y - lastMouseY;
    lastMouseX = x;
    lastMouseY = y;

    if (camMode == MODE_WALKTHROUGH) {
        walkYaw   += dx * 0.25f;
        walkPitch  = clampf(walkPitch - dy * 0.25f, -65.0f, 80.0f);
    } else {
        orbitAngleY += dx * 0.35f;
        orbitAngleX  = clampf(orbitAngleX + dy * 0.35f, MIN_ORBIT_AX, MAX_ORBIT_AX);
    }
}

void reshape(int w, int h) {
    winWidth  = std::max(w, 1);
    winHeight = std::max(h, 1);
    glViewport(0, 0, winWidth, winHeight);
    updateProjection();
}

} // namespace

int main(int argc, char** argv) {
    std::srand(static_cast<unsigned>(std::time(nullptr)));
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_MULTISAMPLE);
    glutInitWindowSize(winWidth, winHeight);
    glutInitWindowPosition(80, 60);
    glutCreateWindow("AquaLife: 3D Underwater Aquarium Tunnel");
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glutIgnoreKeyRepeat(1);

    if (gladLoadGL()) {
        std::printf("[OpenGL] Loaded via GLAD: %s | GLSL %s\n",
                    reinterpret_cast<const char*>(glGetString(GL_VERSION)),
                    reinterpret_cast<const char*>(glGetString(GL_SHADING_LANGUAGE_VERSION)));
        initShaders();
    } else {
        std::fprintf(stderr, "[OpenGL] Warning: gladLoadGL failed; using fixed-function fallback.\n");
    }

    initGL();
    initEnvironment();
    initDecor();
    initTunnel();
    initExternalAssets();
    initFish();
    initVisitors();
    initParticles();
    lastTime = glutGet(GLUT_ELAPSED_TIME);
    startTime = lastTime;

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutKeyboardUpFunc(keyboardUp);
    glutSpecialFunc(specialKeys);
    glutSpecialUpFunc(specialKeysUp);
    glutMouseFunc(mouseButton);
    glutMouseWheelFunc(mouseWheel);
    glutMotionFunc(mouseMotion);
    glutTimerFunc(16, update, 0);
    glutMainLoop();
    {
        int elapsedMs = std::max(1, glutGet(GLUT_ELAPSED_TIME) - startTime);
        double avgFps = (totalFramesRendered * 1000.0) / static_cast<double>(elapsedMs);
        std::printf("[Perf] Rendered %lld frames in %.2f s (%.1f avg FPS)\n",
                    totalFramesRendered, elapsedMs / 1000.0, avgFps);
    }
    shutdownShaders();
    getModelManager().clear(true);
    return 0;
}
