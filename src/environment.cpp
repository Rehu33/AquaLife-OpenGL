#include "shader_pipeline.h"
#include "environment.h"
#include "model_loader.h"
#include <GL/freeglut.h>
#include <cmath>
#include <cstdlib>

namespace {

GLuint g_sandList       = 0;
GLuint g_rocksList      = 0;
GLuint g_sandTexId      = 0;
GLuint g_sandNormTexId  = 0;
GLuint g_sandArmTexId   = 0;
GLuint g_shellTexId     = 0;
GLuint g_shellNormTexId = 0;
GLuint g_shellRoughTexId= 0;

float rnd01() { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); }
float rndRange(float a, float b) { return a + (b - a) * rnd01(); }

// Cheap deterministic hash in [0, 1]. Keeps sand colour stable between frames.
float hashf(int i) {
    unsigned int n = static_cast<unsigned int>(i) * 2654435761u;
    return static_cast<float>(n & 0xFFFFu) / 65535.0f;
}

// 8 bubble emitter clusters flanking both sides of the tunnel.
const float EMIT_X[8] = { -6.0f, -9.5f, -6.2f, -11.0f,  6.0f,  9.5f,  6.2f,  11.0f };
const float EMIT_Z[8] = { -16.0f, -4.0f,  8.0f,  17.0f, -14.0f,  2.0f, 12.0f, -6.0f };

void resetBubble(Bubble& b, bool randomHeight) {
    int e = std::rand() % 8;
    b.x = EMIT_X[e] + rndRange(-0.65f, 0.65f);
    b.z = EMIT_Z[e] + rndRange(-0.65f, 0.65f);
    float floorY = sandHeight(b.x, b.z) + 0.15f;
    b.y = randomHeight ? rndRange(floorY, OCEAN_WATER_LEVEL - 0.6f) : floorY;
    b.speed = rndRange(0.95f, 2.4f);
    b.size = rndRange(0.05f, 0.15f);
    b.wobbleOffset = rndRange(0.0f, 6.28f);
}

void sandVertex(float x, float z) {
    const float e = 0.08f;
    float h = sandHeight(x, z);
    float dhdx = (sandHeight(x + e, z) - sandHeight(x - e, z)) / (2.0f * e);
    float dhdz = (sandHeight(x, z + e) - sandHeight(x, z - e)) / (2.0f * e);
    float nl = std::sqrt(dhdx * dhdx + 1.0f + dhdz * dhdz);
    glNormal3f(-dhdx / nl, 1.0f / nl, -dhdz / nl);
    glTexCoord2f(x * 0.18f, z * 0.18f);
    glVertex3f(x, h, z);
}

struct Rock { float x, z, s, yaw; int col; };

// Reef boulders arranged along both flanks of the tunnel and outer shelves.
const Rock ROCKS[] = {
    // Left reef bank (x < -6)
    { -7.2f, -18.0f, 0.95f,  20.0f, 0}, { -8.6f, -16.8f, 0.60f,  70.0f, 1},
    {-12.5f, -14.0f, 1.35f,  15.0f, 2}, { -7.0f,  -9.5f, 0.75f, -30.0f, 3},
    {-10.5f,  -6.0f, 1.15f,  45.0f, 0}, { -6.8f,  -1.5f, 0.65f,  80.0f, 1},
    {-14.0f,   2.5f, 1.50f, -15.0f, 2}, { -7.4f,   6.0f, 0.85f,  55.0f, 3},
    {-11.0f,  11.5f, 1.25f,  30.0f, 0}, { -7.2f,  15.5f, 0.80f,  10.0f, 1},
    {-16.5f,  19.0f, 1.60f, -50.0f, 2}, {-21.0f, -20.0f, 1.85f,  25.0f, 3},
    {-22.5f,   4.0f, 1.70f, -20.0f, 0}, {-20.0f,  22.0f, 1.55f,  60.0f, 2},

    // Right reef bank (x > +6)
    {  7.2f, -17.5f, 0.90f, -25.0f, 1}, {  9.0f, -15.5f, 0.65f,  40.0f, 2},
    { 13.0f, -12.0f, 1.40f,  10.0f, 0}, {  6.9f,  -7.5f, 0.70f,  65.0f, 3},
    { 11.2f,  -3.5f, 1.20f, -35.0f, 1}, {  7.1f,   1.5f, 0.72f,  50.0f, 2},
    { 15.0f,   4.5f, 1.55f, -10.0f, 3}, {  7.5f,   8.5f, 0.88f,  75.0f, 0},
    { 10.8f,  13.5f, 1.15f, -45.0f, 1}, {  7.0f,  17.5f, 0.78f,  20.0f, 2},
    { 17.5f,  20.5f, 1.65f,  35.0f, 3}, { 22.0f, -19.0f, 1.80f, -60.0f, 0},
    { 23.0f,   2.0f, 1.75f,  15.0f, 1}, { 20.5f,  23.0f, 1.50f, -30.0f, 2},

    // Beyond tunnel portals
    { -3.0f, -26.5f, 1.10f,  18.0f, 3}, {  3.5f, -27.5f, 1.25f, -22.0f, 0},
    { -4.0f,  26.5f, 1.05f,  42.0f, 1}, {  4.2f,  27.0f, 1.20f, -12.0f, 2}
};

const float ROCK_COL[4][3] = {
    {0.40f, 0.41f, 0.39f},   // grey
    {0.34f, 0.32f, 0.29f},   // brown-grey
    {0.48f, 0.45f, 0.39f},   // light stone
    {0.28f, 0.30f, 0.33f}    // slate
};

void buildSandList() {
    if (g_sandList) return;
    g_sandList = glGenLists(1);
    glNewList(g_sandList, GL_COMPILE);

    GLfloat noSpec[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, noSpec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 0.0f);

    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    const int NX = 48, NZ = 48;
    const float x0 = -OCEAN_WIDTH / 2.0f, z0 = -OCEAN_DEPTH / 2.0f;
    const float dx = OCEAN_WIDTH / NX, dz = OCEAN_DEPTH / NZ;

    for (int i = 0; i < NX; ++i) {
        for (int j = 0; j < NZ; ++j) {
            float xa = x0 + i * dx, xb = xa + dx;
            float za = z0 + j * dz, zb = za + dz;
            float h = hashf(i * 31 + j * 7);
            glColor3f(0.96f - 0.05f * h, 0.94f - 0.05f * h, 0.88f - 0.06f * h);
            glBegin(GL_QUADS);
            sandVertex(xa, za);
            sandVertex(xb, za);
            sandVertex(xb, zb);
            sandVertex(xa, zb);
            glEnd();
        }
    }

    glDisable(GL_COLOR_MATERIAL);
    glEndList();
}

void buildRocksList() {
    if (g_rocksList) return;
    g_rocksList = glGenLists(1);
    glNewList(g_rocksList, GL_COMPILE);

    GLfloat spec[] = { 0.06f, 0.06f, 0.06f, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 5.0f);

    for (const Rock& r : ROCKS) {
        float baseY = sandHeight(r.x, r.z);
        GLfloat c[4] = { ROCK_COL[r.col][0], ROCK_COL[r.col][1], ROCK_COL[r.col][2], 1.0f };
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, c);

        // Main boulder body
        glPushMatrix();
        glTranslatef(r.x, baseY + r.s * 0.30f, r.z);
        glRotatef(r.yaw, 0.0f, 1.0f, 0.0f);
        glScalef(r.s * 1.35f, r.s * 0.78f, r.s);
        glutSolidSphere(1.0, 14, 10);
        glPopMatrix();

        // Secondary stacked stone lump
        glPushMatrix();
        glTranslatef(r.x + r.s * 0.35f, baseY + r.s * 0.62f, r.z - r.s * 0.22f);
        glRotatef(r.yaw + 35.0f, 0.0f, 1.0f, 0.0f);
        glScalef(r.s * 0.72f, r.s * 0.52f, r.s * 0.68f);
        glutSolidSphere(1.0, 10, 8);
        glPopMatrix();

        // Small base rock accent for larger clusters
        if (r.s >= 1.1f) {
            glPushMatrix();
            glTranslatef(r.x - r.s * 0.55f, baseY + r.s * 0.22f, r.z + r.s * 0.35f);
            glRotatef(r.yaw - 40.0f, 0.0f, 1.0f, 0.0f);
            glScalef(r.s * 0.55f, r.s * 0.40f, r.s * 0.50f);
            glutSolidSphere(1.0, 9, 7);
            glPopMatrix();
        }
    }

    glEndList();
}

// Volumetric light shaft ribbon descending from the ocean surface.
void drawLightRibbon(float centerX, float centerZ, float bottomY, float phase, bool horizontalX) {
    const int verticalSteps = 14;
    const int widthSteps = 8;
    const float topY = OCEAN_WATER_LEVEL - 0.45f;

    float brightness = 0.85f + 0.15f * std::sin(globalTime * 0.6f + phase);
    float nightFactor = mixf(0.28f, 1.0f, dayFactor);

    for (int row = 0; row < verticalSteps; ++row) {
        glBegin(GL_QUAD_STRIP);
        for (int col = 0; col <= widthSteps; ++col) {
            float across = -1.0f + 2.0f * col / static_cast<float>(widthSteps);
            float sideFade = 1.0f - across * across;

            for (int edge = 0; edge < 2; ++edge) {
                float t = (row + edge) / static_cast<float>(verticalSteps);
                float y = topY + (bottomY - topY) * t;
                float halfWidth = 0.30f + 1.10f * t;
                float sway = std::sin(globalTime * 0.38f + phase + t * 1.4f) * 0.26f;

                float x = centerX + 0.9f * t + sway;
                float z = centerZ + 0.35f * t;
                if (horizontalX) x += across * halfWidth;
                else             z += across * halfWidth;

                float topFade = clamp01(t / 0.12f);
                float bottomFade = 1.0f - t;
                float alpha = 0.085f * brightness * sideFade * topFade * bottomFade * nightFactor;

                glColor4f(0.62f, 0.86f, 1.0f, alpha);
                glVertex3f(x, y, z);
            }
        }
        glEnd();
    }
}

// One bushy plant: leaves fanning out from a root on the seabed, each swaying.
void drawOnePlant(const Plant& p) {
    const int leaves = (p.segments > 0) ? p.segments : 7;
    const float greens[3][3] = {
        {0.12f, 0.50f, 0.18f},
        {0.18f, 0.62f, 0.22f},
        {0.08f, 0.40f, 0.16f}
    };

    glPushMatrix();
    glTranslatef(p.x, sandHeight(p.x, p.z) - 0.03f, p.z);

    const float widthMul = (p.segmentLength > 0.0f) ? p.segmentLength : 1.0f;

    for (int i = 0; i < leaves; ++i) {
        float a    = i * 2.0f * static_cast<float>(M_PI) / leaves + p.swayOffset * 0.5f;
        float tilt = 0.22f + 0.26f * ((i % 3) / 2.0f);
        float len  = p.height * (0.75f + 0.25f * ((i * 7) % 5) / 4.0f);
        float sway = std::sin(globalTime * 0.9f + p.swayOffset + i * 0.4f)
                   * 0.38f * (0.6f + 0.2f * (i % 2));

        // Leaf direction (mostly upward) and horizontal side vector
        float dx = std::cos(a) * std::sin(tilt);
        float dy = std::cos(tilt);
        float dz = std::sin(a) * std::sin(tilt);
        float sxv = -dz, szv = dx;
        float sl = std::sqrt(sxv * sxv + szv * szv);
        if (sl < 1e-4f) { sxv = 1.0f; szv = 0.0f; sl = 1.0f; }
        sxv /= sl; szv /= sl;

        // Include sway in tangent along leaf so lighting follows blade bend
        float tx = dx * len + sway;
        float ty = dy * len;
        float tz = dz * len;
        float nx = ty * szv;
        float ny = tz * sxv - tx * szv;
        float nz = -ty * sxv;
        float nl = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; }

        float w0 = 0.10f * widthMul;
        float w1 = 0.20f * widthMul;
        float tM = 0.55f;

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
        point(1.0f, 0.0f, Tx, Ty, Tz);

        const float* c = greens[i % 3];
        GLfloat mat[4] = { c[0], c[1], c[2], 1.0f };
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, mat);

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

float sandHeight(float x, float z) {
    float dunes = 0.14f * std::sin(x * 0.45f) * std::cos(z * 0.55f)
                + 0.07f * std::sin(x * 1.40f + z * 1.10f);

    // Gently recessed floor around the tunnel corridor, rising toward outer reef banks
    float flank = clamp01((std::fabs(x) - 5.5f) / 22.0f);
    float shelf = flank * flank * 1.45f;

    float endShelf = clamp01((std::fabs(z) - 24.0f) / 8.0f);
    shelf += endShelf * endShelf * 0.65f;

    return -0.25f + shelf + dunes;
}

void initEnvironment() {
    bubbles.clear();
    bubbles.reserve(96);
    for (int i = 0; i < 96; ++i) {
        Bubble b;
        resetBubble(b, true);
        bubbles.push_back(b);
    }

    plants.clear();
    plants.reserve(36);
    for (int i = 0; i < 36; ++i) {
        Plant p;
        // Sample seabed positions strictly outside the tunnel footprint and shipwreck
        for (int attempt = 0; attempt < 32; ++attempt) {
            p.x = rndRange(-26.5f, 26.5f);
            p.z = rndRange(-26.5f, 26.5f);
            float dxShip = p.x - 12.2f;
            float dzShip = p.z -  8.8f;
            bool nearShip = (dxShip * dxShip + dzShip * dzShip) < (3.4f * 3.4f);
            if (!isInsideTunnelFootprint(p.x, p.z, 1.25f) && !nearShip) break;
        }
        if (isInsideTunnelFootprint(p.x, p.z, 1.25f)) {
            p.x = (i % 2 == 0) ? -9.5f : 9.5f;
        }
        p.height = rndRange(2.4f, 5.2f);
        p.segments = 7 + (i % 3);          // leaf count per plant
        p.segmentLength = rndRange(0.85f, 1.25f); // leaf width multiplier
        p.swayOffset = rndRange(0.0f, 6.28f);
        plants.push_back(p);
    }

    g_sandTexId      = getModelManager().loadTexture("assets/textures/sand_01_diff_1k.jpg");
    g_sandNormTexId  = getModelManager().loadTexture("assets/textures/sand_01_nor_gl_1k.jpg");
    g_sandArmTexId   = getModelManager().loadTexture("assets/textures/sand_01_arm_1k.jpg");
    g_shellTexId     = getModelManager().loadTexture("assets/textures/shell_floor_01_diff_1k.jpg");
    g_shellNormTexId = getModelManager().loadTexture("assets/textures/shell_floor_01_nor_gl_1k.jpg");
    g_shellRoughTexId= getModelManager().loadTexture("assets/textures/shell_floor_01_rough_1k.jpg");
    buildSandList();
    buildRocksList();
}

void updateBubbles(float dt) {
    for (auto& b : bubbles) {
        b.y += b.speed * dt;
        if (b.y > OCEAN_WATER_LEVEL - 0.35f) {
            resetBubble(b, false);
        }
    }
}

void drawSandBottom() {
    if (!g_sandList) buildSandList();

    glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT);
    bool useShader = beginUnderwaterShader(true, 1.45f, 0.86f, 0.24f);
    if (useShader) {
        if (GLAD_GL_VERSION_3_3) {
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D, g_shellRoughTexId);
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D, g_shellNormTexId);
            glActiveTexture(GL_TEXTURE3);
            glBindTexture(GL_TEXTURE_2D, g_shellTexId);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, g_sandArmTexId);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, g_sandNormTexId);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, g_sandTexId);
        }
        const float tint[3]    = { 1.0f, 1.0f, 1.0f };
        const float baseDif[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        setUnderwaterMaterialUniforms(
            g_sandTexId != 0,
            g_sandNormTexId != 0,
            g_sandArmTexId != 0,
            tint,
            baseDif,
            0.16f,
            1.45f,
            1);
        setUnderwaterSecondaryBed(
            g_shellTexId != 0,
            g_shellNormTexId != 0,
            g_shellRoughTexId != 0,
            0.09f);
        glCallList(g_sandList);
        endShader();
    } else {
        if (g_sandTexId != 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, g_sandTexId);
        } else {
            glDisable(GL_TEXTURE_2D);
        }
        glCallList(g_sandList);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glPopAttrib();
}

void drawRocks() {
    if (!g_rocksList) buildRocksList();

    glPushAttrib(GL_LIGHTING_BIT | GL_CURRENT_BIT);
    glCallList(g_rocksList);
    glPopAttrib();
}

void drawPlants() {
    glPushAttrib(GL_LIGHTING_BIT | GL_CURRENT_BIT);
    GLfloat noSpecular[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, noSpecular);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 0.0f);

    for (const auto& p : plants) {
        drawOnePlant(p);
    }
    glPopAttrib();
}

void drawBubbles() {
    glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    GLfloat bubbleColor[] = { 0.90f, 0.95f, 1.0f, 0.35f };
    GLfloat bubbleSpec[]  = { 1.0f, 1.0f, 1.0f, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, bubbleColor);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, bubbleSpec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 120.0f);

    for (const auto& b : bubbles) {
        glPushMatrix();
        float wobbleX = std::sin(globalTime * 3.0f + b.wobbleOffset) * 0.22f;
        float wobbleZ = std::cos(globalTime * 3.0f + b.wobbleOffset) * 0.22f;
        glTranslatef(b.x + wobbleX, b.y, b.z + wobbleZ);
        glutSolidSphere(b.size, 10, 10);
        glPopMatrix();
    }
    glPopAttrib();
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

    // 4 deep flanking shafts + 2 overhead shafts stopping cleanly above the tunnel arch
    struct ShaftSpec { float x, z, bottomY; };
    const ShaftSpec shafts[6] = {
        { -9.0f, -12.0f, 0.2f },
        {  9.5f, -10.0f, 0.2f },
        { -8.5f,   7.5f, 0.2f },
        {  9.0f,   9.5f, 0.2f },
        { -0.5f,  -7.0f, TUNNEL_CURB_H + TUNNEL_RADIUS + 0.5f },
        {  0.5f,   8.0f, TUNNEL_CURB_H + TUNNEL_RADIUS + 0.5f }
    };

    for (int i = 0; i < 6; ++i) {
        float phase = i * 1.45f;
        drawLightRibbon(shafts[i].x, shafts[i].z, shafts[i].bottomY, phase, true);
        drawLightRibbon(shafts[i].x, shafts[i].z, shafts[i].bottomY, phase, false);
    }

    glPopAttrib();
}
