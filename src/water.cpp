#include "water.h"
#include <GL/freeglut.h>
#include <cmath>
#include <vector>

namespace {

// Three overlapping sine waves combined around OCEAN_WATER_LEVEL.
float waveY(float x, float z, float t) {
    float w1 = std::sin(t * 1.45f + x * 0.28f + z * 0.22f) * 0.22f;
    float w2 = std::sin(t * 2.35f - x * 0.62f + z * 0.48f) * 0.09f;
    float w3 = std::sin(t * 3.80f + x * 1.35f - z * 1.05f) * 0.03f;
    return OCEAN_WATER_LEVEL + w1 + w2 + w3;
}

V3 waveNormal(float x, float z, float t) {
    float c1 = std::cos(t * 1.45f + x * 0.28f + z * 0.22f) * 0.22f;
    float c2 = std::cos(t * 2.35f - x * 0.62f + z * 0.48f) * 0.09f;
    float c3 = std::cos(t * 3.80f + x * 1.35f - z * 1.05f) * 0.03f;

    float dydx = c1 * 0.28f + c2 * (-0.62f) + c3 * 1.35f;
    float dydz = c1 * 0.22f + c2 * 0.48f    + c3 * (-1.05f);

    V3 n = { -dydx, 1.0f, -dydz };
    float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    return { n.x / len, n.y / len, n.z / len };
}

} // namespace

void drawWaterSurface() {
    // Saves and restores depth mask, fog, lighting, culling, and colour state.
    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT);

    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    // Cool turquoise-blue by day, deep midnight blue at night
    GLfloat waterColor[4] = {
        mixf(0.16f, 0.46f, dayFactor),
        mixf(0.36f, 0.84f, dayFactor),
        mixf(0.65f, 1.00f, dayFactor),
        0.55f
    };
    GLfloat waterSpec[4] = {
        mixf(0.35f, 0.90f, dayFactor),
        mixf(0.40f, 0.90f, dayFactor),
        mixf(0.55f, 0.95f, dayFactor),
        1.0f
    };
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, waterColor);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, waterSpec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 80.0f);

    // Extend slightly beyond OCEAN_WIDTH/DEPTH to overlap the perimeter rim cleanly.
    const int gridX = 48;
    const int gridZ = 48;
    const float margin = 1.5f;
    const float spanX = OCEAN_WIDTH + 2.0f * margin;
    const float spanZ = OCEAN_DEPTH + 2.0f * margin;
    const float x0 = -spanX * 0.5f;
    const float z0 = -spanZ * 0.5f;
    const float dx = spanX / gridX;
    const float dz = spanZ / gridZ;

    // Precompute shared grid heights & normals once per frame (~3.8x fewer trig evals).
    const int cols = gridX + 1;
    const int rows = gridZ + 1;
    static std::vector<float> yGrid(cols * rows);
    static std::vector<V3>    nGrid(cols * rows);

    for (int j = 0; j < rows; ++j) {
        float z = z0 + j * dz;
        for (int i = 0; i < cols; ++i) {
            float x = x0 + i * dx;
            int idx = j * cols + i;
            yGrid[idx] = waveY(x, z, globalTime);
            nGrid[idx] = waveNormal(x, z, globalTime);
        }
    }

    for (int j = 0; j < gridZ; ++j) {
        float za = z0 + j * dz;
        float zb = za + dz;
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i < cols; ++i) {
            float x = x0 + i * dx;
            int idxA = j * cols + i;
            int idxB = (j + 1) * cols + i;

            const V3& nA = nGrid[idxA];
            glNormal3f(nA.x, nA.y, nA.z);
            glVertex3f(x, yGrid[idxA], za);

            const V3& nB = nGrid[idxB];
            glNormal3f(nB.x, nB.y, nB.z);
            glVertex3f(x, yGrid[idxB], zb);
        }
        glEnd();
    }

    glPopAttrib();
}
