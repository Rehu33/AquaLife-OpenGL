#include "environment.h"
#include <GL/freeglut.h>
#include <cmath>
#include <cstdlib>

namespace {

float rnd01() { return (float)rand() / (float)RAND_MAX; }
float rndRange(float a, float b) { return a + (b - a) * rnd01(); }

// Cheap deterministic hash in [0, 1]. Keeps sand colour stable between frames.
float hashf(int i) {
    unsigned int n = (unsigned int)i * 2654435761u;
    return (float)(n & 0xFFFFu) / 65535.0f;
}

// Bubbles leave from four clusters, so they rise in columns like the reference.
const float EMIT_X[4] = { -6.0f, -2.0f, 3.0f, 6.5f };
const float EMIT_Z[4] = { -4.5f,  3.5f, -2.0f, 4.0f };

void resetBubble(Bubble& b, bool randomHeight) {
    int e = rand() % 4;
    b.x = EMIT_X[e] + rndRange(-0.5f, 0.5f);
    b.z = EMIT_Z[e] + rndRange(-0.5f, 0.5f);
    b.y = randomHeight ? rndRange(0.4f, WATER_LEVEL - 0.6f) : 0.4f;
    b.speed = rndRange(0.9f, 2.2f);
    b.size = rndRange(0.05f, 0.14f);
    b.wobbleOffset = rndRange(0.0f, 6.28f);
}

// Sand top surface: gentle hills, not a flat sheet.
float sandHeight(float x, float z) {
    return 0.25f
         + 0.10f * std::sin(x * 0.7f) * std::cos(z * 0.9f)
         + 0.05f * std::sin(x * 2.3f + z * 1.7f);
}

void sandVertex(float x, float z) {
    const float e = 0.05f;
    float h = sandHeight(x, z);
    float dhdx = (sandHeight(x + e, z) - sandHeight(x - e, z)) / (2.0f * e);
    float dhdz = (sandHeight(x, z + e) - sandHeight(x, z - e)) / (2.0f * e);
    float nl = std::sqrt(dhdx * dhdx + 1.0f + dhdz * dhdz);
    glNormal3f(-dhdx / nl, 1.0f / nl, -dhdz / nl);
    glVertex3f(x, h, z);
}

struct Rock { float x, z, s, yaw; int col; };

const Rock ROCKS[] = {
    {-8.0f, -5.0f, 0.70f,  20.0f, 0}, {-7.0f, -4.0f, 0.45f,  70.0f, 1},
    {-8.5f, -3.0f, 0.35f,  10.0f, 2}, {-8.0f,  5.0f, 0.60f, -30.0f, 3},
    {-6.8f,  4.5f, 0.40f,  40.0f, 0}, {-9.0f,  1.0f, 0.30f,  80.0f, 1},
    { 8.0f, -5.0f, 0.65f, -15.0f, 2}, { 7.0f, -4.2f, 0.42f,  55.0f, 3},
    { 8.6f,  0.5f, 0.38f,  30.0f, 0}, { 8.0f,  5.2f, 0.55f,  10.0f, 1},
    { 7.2f,  4.8f, 0.35f, -50.0f, 2}, {-1.5f, -6.2f, 0.40f,  25.0f, 3},
    { 2.0f, -6.5f, 0.50f, -20.0f, 0}, { 0.4f, -6.0f, 0.28f,  60.0f, 2}
};

const float ROCK_COL[4][3] = {
    {0.42f, 0.42f, 0.40f},   // grey
    {0.36f, 0.33f, 0.30f},   // brown-grey
    {0.50f, 0.46f, 0.40f},   // light stone
    {0.30f, 0.31f, 0.33f}    // slate
};

// Light rays: same look as before, but dimmer with a smooth day/night blend.
void drawLightRibbon(float centerX, float centerZ, float phase, bool horizontalX) {
    const int verticalSteps = 12;
    const int widthSteps = 8;
    const float topY = WATER_LEVEL - 0.35f;
    const float bottomY = 0.45f;

    float brightness = 0.85f + 0.15f * std::sin(globalTime * 0.6f + phase);
    float nightFactor = mixf(0.35f, 1.0f, dayFactor);

    for (int row = 0; row < verticalSteps; ++row) {
        glBegin(GL_QUAD_STRIP);
        for (int col = 0; col <= widthSteps; ++col) {
            float across = -1.0f + 2.0f * col / static_cast<float>(widthSteps);
            float sideFade = 1.0f - across * across;

            for (int edge = 0; edge < 2; ++edge) {
                float t = (row + edge) / static_cast<float>(verticalSteps);
                float y = topY + (bottomY - topY) * t;
                float halfWidth = 0.18f + 0.65f * t;
                float sway = std::sin(globalTime * 0.4f + phase + t) * 0.18f;

                float x = centerX + 0.7f * t + sway;
                float z = centerZ + 0.25f * t;
                if (horizontalX) x += across * halfWidth;
                else             z += across * halfWidth;

                float topFade = clamp01(t / 0.12f);
                float bottomFade = 1.0f - t;
                float alpha = 0.10f * brightness * sideFade * topFade * bottomFade * nightFactor;

                glColor4f(0.65f, 0.85f, 1.0f, alpha);
                glVertex3f(x, y, z);
            }
        }
        glEnd();
    }
}

// One bushy plant: several leaves fanning out from a root, each swaying.
void drawOnePlant(const Plant& p) {
    const int leaves = 7;
    const float greens[3][3] = {
        {0.12f, 0.50f, 0.18f},
        {0.18f, 0.62f, 0.22f},
        {0.08f, 0.40f, 0.16f}
    };

    glPushMatrix();
    glTranslatef(p.x, sandHeight(p.x, p.z) - 0.02f, p.z);

    for (int i = 0; i < leaves; i++) {
        float a    = i * 2.0f * (float)M_PI / leaves + p.swayOffset * 0.5f;
        float tilt = 0.25f + 0.25f * ((i % 3) / 2.0f);
        float len  = p.height * (0.75f + 0.25f * ((i * 7) % 5) / 4.0f);
        float sway = std::sin(globalTime * 0.9f + p.swayOffset + i * 0.4f) * 0.35f * (0.6f + 0.2f * (i % 2));

        // Leaf direction (mostly upward) and a horizontal side vector
        float dx = std::cos(a) * std::sin(tilt);
        float dy = std::cos(tilt);
        float dz = std::sin(a) * std::sin(tilt);
        float sxv = -dz, szv = dx;
        float sl = std::sqrt(sxv * sxv + szv * szv);
        if (sl < 1e-4f) { sxv = 1.0f; szv = 0.0f; sl = 1.0f; }
        sxv /= sl; szv /= sl;

        // Normal of the leaf plane
        float nx = dy * szv, ny = dz * sxv - dx * szv, nz = -dy * sxv;
        float nl = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; }

        // Point on the leaf: t = 0 at root .. 1 at tip, w = half width
        auto P = [&](float t, float w, float px[1], float py[1], float pz[1]) {
            (void)px; (void)py; (void)pz;
        };
        (void)P;

        float w0 = 0.10f, w1 = 0.20f;
        float tM = 0.55f;

        // Helper to compute one vertex position
        auto point = [&](float t, float w, float& ox, float& oy, float& oz) {
            ox = dx * len * t + sxv * w + sway * t * t;
            oy = dy * len * t;
            oz = dz * len * t + szv * w;
        };

        float L0x, L0y, L0z, R0x, R0y, R0z, L1x, L1y, L1z, R1x, R1y, R1z, Tx, Ty, Tz;
        point(0.0f, +w0, L0x, L0y, L0z);
        point(0.0f, -w0, R0x, R0y, R0z);
        point(tM,   +w1, L1x, L1y, L1z);
        point(tM,   -w1, R1x, R1y, R1z);
        point(1.0f,  0.0f, Tx, Ty, Tz);

        const float* c = greens[i % 3];
        GLfloat mat[4] = { c[0], c[1], c[2], 1.0f };
        glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, mat);

        glBegin(GL_TRIANGLES);
        glNormal3f(nx, ny, nz);
        glVertex3f(L0x, L0y, L0z); glVertex3f(L1x, L1y, L1z); glVertex3f(R1x, R1y, R1z);
        glVertex3f(L0x, L0y, L0z); glVertex3f(R1x, R1y, R1z); glVertex3f(R0x, R0y, R0z);
        glVertex3f(L1x, L1y, L1z); glVertex3f(Tx, Ty, Tz);    glVertex3f(R1x, R1y, R1z);
        glEnd();
    }
    glPopMatrix();
}

} // namespace

void initEnvironment() {
    for (int i = 0; i < 60; i++) {
        Bubble b;
        resetBubble(b, true);
        bubbles.push_back(b);
    }

    for (int i = 0; i < 16; i++) {
        Plant p;
        p.x = rndRange(-8.5f, 8.5f);
        p.z = rndRange(-6.5f, 6.5f);
        p.height = rndRange(2.5f, 4.5f);
        p.segments = 7;               // number of leaves
        p.segmentLength = 0.0f;       // unused now
        p.swayOffset = rndRange(0.0f, 6.28f);
        plants.push_back(p);
    }
}

void updateBubbles(float dt) {
    for (auto& b : bubbles) {
        b.y += b.speed * dt;
        if (b.y > WATER_LEVEL - 0.3f) {
            resetBubble(b, false);
        }
    }
}

void drawSandBottom() {
    GLfloat noSpec[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glMaterialfv(GL_FRONT, GL_SPECULAR, noSpec);
    glMaterialf(GL_FRONT, GL_SHININESS, 0.0f);

    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT, GL_AMBIENT_AND_DIFFUSE);

    const int NX = 24, NZ = 18;
    const float x0 = -TANK_WIDTH / 2.0f, z0 = -TANK_DEPTH / 2.0f;
    const float dx = TANK_WIDTH / NX, dz = TANK_DEPTH / NZ;

    for (int i = 0; i < NX; i++) {
        for (int j = 0; j < NZ; j++) {
            float xa = x0 + i * dx, xb = xa + dx;
            float za = z0 + j * dz, zb = za + dz;
            float h = hashf(i * 31 + j * 7);
glColor3f(0.95f - 0.04f * h, 0.94f - 0.04f * h, 0.90f - 0.05f * h);
            glBegin(GL_QUADS);
            sandVertex(xa, za);
            sandVertex(xb, za);
            sandVertex(xb, zb);
            sandVertex(xa, zb);
            glEnd();
        }
    }
    glDisable(GL_COLOR_MATERIAL);
}

void drawRocks() {
    GLfloat spec[] = { 0.05f, 0.05f, 0.05f, 1.0f };
    glMaterialfv(GL_FRONT, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT, GL_SHININESS, 4.0f);

    for (const Rock& r : ROCKS) {
        GLfloat c[4] = { ROCK_COL[r.col][0], ROCK_COL[r.col][1], ROCK_COL[r.col][2], 1.0f };
        glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, c);

        // Main body
        glPushMatrix();
        glTranslatef(r.x, sandHeight(r.x, r.z) + r.s * 0.35f, r.z);
        glRotatef(r.yaw, 0.0f, 1.0f, 0.0f);
        glScalef(r.s * 1.3f, r.s * 0.8f, r.s);
        glutSolidSphere(1.0, 14, 10);
        glPopMatrix();

        // Smaller lump on top, so the rock is not a plain ellipsoid
        glPushMatrix();
        glTranslatef(r.x + r.s * 0.35f, sandHeight(r.x, r.z) + r.s * 0.65f, r.z - r.s * 0.2f);
        glRotatef(r.yaw + 35.0f, 0.0f, 1.0f, 0.0f);
        glScalef(r.s * 0.7f, r.s * 0.5f, r.s * 0.65f);
        glutSolidSphere(1.0, 10, 8);
        glPopMatrix();
    }
}

void drawPlants() {
    GLfloat noSpecular[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glMaterialfv(GL_FRONT, GL_SPECULAR, noSpecular);
    glMaterialf(GL_FRONT, GL_SHININESS, 0.0f);

    for (const auto& p : plants) {
        drawOnePlant(p);
    }
}

void drawBubbles() {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    GLfloat bubbleColor[] = { 0.9f, 0.95f, 1.0f, 0.35f };
    GLfloat bubbleSpec[]  = { 1.0f, 1.0f, 1.0f, 1.0f };
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, bubbleColor);
    glMaterialfv(GL_FRONT, GL_SPECULAR, bubbleSpec);
    glMaterialf(GL_FRONT, GL_SHININESS, 120.0f);

    for (const auto& b : bubbles) {
        glPushMatrix();
        float wobbleX = std::sin(globalTime * 3.0f + b.wobbleOffset) * 0.2f;
        float wobbleZ = std::cos(globalTime * 3.0f + b.wobbleOffset) * 0.2f;
        glTranslatef(b.x + wobbleX, b.y, b.z + wobbleZ);
        glutSolidSphere(b.size, 10, 10);
        glPopMatrix();
    }
}

void drawLightRays() {
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT |
                 GL_CURRENT_BIT | GL_LIGHTING_BIT);

    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glShadeModel(GL_SMOOTH);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    const float positions[3][2] = {
        {-6.0f, -3.5f},
        {-1.5f,  1.0f},
        { 4.0f, -2.5f}
    };

    for (int i = 0; i < 3; ++i) {
        float phase = i * 1.7f;
        drawLightRibbon(positions[i][0], positions[i][1], phase, true);
        drawLightRibbon(positions[i][0], positions[i][1], phase, false);
    }

    glPopAttrib();
}