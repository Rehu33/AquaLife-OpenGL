#include "water.h"
#include <cmath>
#include <GL/freeglut.h>

// Three low-amplitude waves combined. Average height stays at WATER_LEVEL.
static float waveY(float x, float z, float t) {
    float w1 = std::sin(t * 1.6f + x * 0.45f + z * 0.35f) * 0.16f;
    float w2 = std::sin(t * 2.7f - x * 0.90f + z * 0.70f) * 0.06f;
    float w3 = std::sin(t * 4.1f + x * 1.70f - z * 1.30f) * 0.02f;
    return WATER_LEVEL + w1 + w2 + w3;
}

static V3 waveNormal(float x, float z, float t) {
    float c1 = std::cos(t * 1.6f + x * 0.45f + z * 0.35f) * 0.16f;
    float c2 = std::cos(t * 2.7f - x * 0.90f + z * 0.70f) * 0.06f;
    float c3 = std::cos(t * 4.1f + x * 1.70f - z * 1.30f) * 0.02f;

    float dydx = c1 * 0.45f + c2 * (-0.90f) + c3 * 1.70f;
    float dydz = c1 * 0.35f + c2 * 0.70f    + c3 * (-1.30f);

    V3 n = { -dydx, 1.0f, -dydz };
    float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    return { n.x / len, n.y / len, n.z / len };
}

void drawWaterSurface() {
    // Saves and restores depth mask, fog, lighting and colour state.
    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT);

    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    // Cool blue by day, deeper blue at night
    GLfloat waterColor[4] = {
        mixf(0.20f, 0.50f, dayFactor),
        mixf(0.42f, 0.85f, dayFactor),
        mixf(0.70f, 1.00f, dayFactor),
        0.55f
    };
    GLfloat waterSpec[4] = { 0.9f, 0.9f, 0.9f, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, waterColor);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, waterSpec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 80.0f);

    const int gridX = 40;
    const int gridZ = 30;
    const float x0 = -TANK_WIDTH / 2.0f, z0 = -TANK_DEPTH / 2.0f;
    const float dx = TANK_WIDTH / gridX, dz = TANK_DEPTH / gridZ;

    glBegin(GL_QUADS);
    for (int i = 0; i < gridX; i++) {
        for (int j = 0; j < gridZ; j++) {
            float x1 = x0 + i * dx,       x2 = x1 + dx;
            float z1 = z0 + j * dz,       z2 = z1 + dz;

            V3 n;
            n = waveNormal(x1, z2, globalTime); glNormal3f(n.x, n.y, n.z);
            glVertex3f(x1, waveY(x1, z2, globalTime), z2);

            n = waveNormal(x2, z2, globalTime); glNormal3f(n.x, n.y, n.z);
            glVertex3f(x2, waveY(x2, z2, globalTime), z2);

            n = waveNormal(x2, z1, globalTime); glNormal3f(n.x, n.y, n.z);
            glVertex3f(x2, waveY(x2, z1, globalTime), z1);

            n = waveNormal(x1, z1, globalTime); glNormal3f(n.x, n.y, n.z);
            glVertex3f(x1, waveY(x1, z1, globalTime), z1);
        }
    }
    glEnd();

    glPopAttrib();
}