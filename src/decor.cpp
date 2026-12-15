#include "decor.h"
#include "common.h"
#include "environment.h"

#include <GL/freeglut.h>
#include <cmath>

namespace {

GLuint g_decorList = 0;

GLUquadric* quadric() {
    static GLUquadric* q = nullptr;
    if (!q) {
        q = gluNewQuadric();
        gluQuadricNormals(q, GLU_SMOOTH);
    }
    return q;
}

void setMat(float r, float g, float b, float shine = 10.0f) {
    GLfloat c[4]    = { r, g, b, 1.0f };
    GLfloat spec[4] = { 0.15f, 0.15f, 0.15f, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, c);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shine);
}

// Deterministic hash in [0, 1). Same layout every frame, no rand() needed.
float hash01(unsigned int n) {
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return (n & 0xFFFFFFu) / 16777216.0f;
}

// Branching coral. Grows along +Y from the current origin.
void coralBranch(float len, float rad, int depth, unsigned int seed) {
    glPushMatrix();
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);      // cylinder axis +Z -> +Y
    glutSolidCylinder(rad, len, 7, 1);
    glPopMatrix();
    glTranslatef(0.0f, len, 0.0f);

    if (depth == 0) {
        glutSolidSphere(rad * 1.8f, 7, 5);    // rounded tip
        return;
    }

    for (int i = 0; i < 3; ++i) {
        glPushMatrix();
        glRotatef(i * 120.0f + 40.0f * hash01(seed + static_cast<unsigned int>(i)), 0.0f, 1.0f, 0.0f);
        glRotatef(25.0f + 20.0f * hash01(seed * 7u + static_cast<unsigned int>(i)), 1.0f, 0.0f, 0.0f);
        coralBranch(len * 0.7f, rad * 0.72f, depth - 1, seed * 3u + static_cast<unsigned int>(i) + 1u);
        glPopMatrix();
    }
}

void drawCoral(float x, float z, float scale, float r, float g, float b, unsigned int seed) {
    float baseY = sandHeight(x, z);
    glPushMatrix();
    glTranslatef(x, baseY - 0.04f, z);
    glScalef(scale, scale, scale);
    setMat(r, g, b, 6.0f);
    coralBranch(1.0f, 0.12f, 3, seed);
    glPopMatrix();
}

// One closed cylindrical piece of wood. Axis is +Z before yaw and pitch.
void drawLog(float x, float y, float z, float len, float r0, float r1,
             float pitch, float yaw) {
    glPushMatrix();
    glTranslatef(x, y, z);
    glRotatef(yaw, 0.0f, 1.0f, 0.0f);
    glRotatef(pitch, 1.0f, 0.0f, 0.0f);

    gluCylinder(quadric(), r0, r1, len, 10, 1);

    // End cap at z = 0 (facing -Z)
    glPushMatrix();
    glRotatef(180.0f, 1.0f, 0.0f, 0.0f);
    gluDisk(quadric(), 0.0, r0, 10, 1);
    glPopMatrix();

    // End cap at z = len (facing +Z)
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, len);
    gluDisk(quadric(), 0.0, r1, 10, 1);
    glPopMatrix();

    glPopMatrix();
}

void drawDriftwood(float x, float z, float yawOffset) {
    float baseY = sandHeight(x, z);
    setMat(0.38f, 0.27f, 0.17f, 4.0f);

    glPushMatrix();
    glTranslatef(x, baseY + 0.14f, z);
    glRotatef(yawOffset, 0.0f, 1.0f, 0.0f);

    drawLog(-2.2f, 0.16f, 0.0f, 4.8f, 0.42f, 0.28f,  3.0f,  86.0f);
    drawLog( 0.6f, 0.20f, 0.0f, 2.4f, 0.28f, 0.15f, -52.0f,  58.0f);
    drawLog(-1.0f, 0.18f, 0.0f, 2.0f, 0.24f, 0.13f, -34.0f, -68.0f);

    glPopMatrix();
}

void drawShipwreck(float x, float z) {
    float baseY = sandHeight(x, z);
    glPushMatrix();
    glTranslatef(x, baseY - 0.06f, z);
    glRotatef(-28.0f, 0.0f, 1.0f, 0.0f);
    glRotatef(6.0f, 0.0f, 0.0f, 1.0f); // slight list into the sand

    setMat(0.32f, 0.23f, 0.14f, 4.0f);
    // Hull
    glPushMatrix();
    glTranslatef(0.0f, 0.55f, 0.0f);
    glScalef(4.4f, 1.1f, 1.9f);
    glutSolidCube(1.0);
    glPopMatrix();

    // Cabin on deck
    glPushMatrix();
    glTranslatef(-0.85f, 1.40f, 0.0f);
    glScalef(1.9f, 0.85f, 1.25f);
    glutSolidCube(1.0);
    glPopMatrix();

    // Mast
    glPushMatrix();
    glTranslatef(0.9f, 1.05f, 0.0f);
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluCylinder(quadric(), 0.07f, 0.045f, 2.7f, 8, 1);
    glPopMatrix();

    // Algae patch
    setMat(0.20f, 0.45f, 0.25f, 4.0f);
    glPushMatrix();
    glTranslatef(-0.4f, 1.02f, 0.55f);
    glScalef(1.3f, 0.22f, 0.65f);
    glutSolidSphere(0.5, 8, 6);
    glPopMatrix();

    glPopMatrix();
}

void drawStarfish(float x, float z, float size, float yaw) {
    float baseY = sandHeight(x, z);
    setMat(0.95f, 0.45f, 0.15f, 8.0f);
    glPushMatrix();
    glTranslatef(x, baseY + 0.05f, z);
    glRotatef(yaw, 0.0f, 1.0f, 0.0f);

    const float apexY = 0.10f * size;
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < 10; ++i) {
        float a0 = i * (2.0f * static_cast<float>(M_PI) / 10.0f);
        float a1 = (i + 1) * (2.0f * static_cast<float>(M_PI) / 10.0f);
        float r0 = (i % 2 == 0) ? size : size * 0.42f;
        float r1 = ((i + 1) % 2 == 0) ? size : size * 0.42f;

        V3 p0 = { 0.0f, apexY, 0.0f };
        V3 p1 = { r0 * std::cos(a0), 0.0f, r0 * std::sin(a0) };
        V3 p2 = { r1 * std::cos(a1), 0.0f, r1 * std::sin(a1) };

        V3 n = v3cross(v3sub(p2, p0), v3sub(p1, p0));
        if (n.y < 0.0f) n = v3scale(n, -1.0f);
        float len = std::sqrt(v3dot(n, n));
        if (len > 1e-5f) n = v3scale(n, 1.0f / len);

        glNormal3f(n.x, n.y, n.z);
        glVertex3f(p0.x, p0.y, p0.z);
        glVertex3f(p1.x, p1.y, p1.z);
        glVertex3f(p2.x, p2.y, p2.z);
    }
    glEnd();

    glPopMatrix();
}

void drawShell(float x, float z, float s, float r, float g, float b) {
    float baseY = sandHeight(x, z);
    setMat(r, g, b, 30.0f);
    glPushMatrix();
    glTranslatef(x, baseY + 0.10f * s, z);
    glScalef(s, s * 0.52f, s * 0.82f);
    glutSolidSphere(0.5, 8, 6);
    glPopMatrix();
}

void drawGravel() {
    for (unsigned int i = 0; i < 460; ++i) {
        float x = (hash01(i * 3u + 1u) - 0.5f) * OCEAN_WIDTH * 0.90f;
        float z = (hash01(i * 3u + 2u) - 0.5f) * OCEAN_DEPTH * 0.90f;
        if (isInsideTunnelFootprint(x, z, 0.35f)) continue;

        float s = 0.12f + 0.14f * hash01(i * 3u + 3u);
        float shade = 0.48f + 0.26f * hash01(i * 5u + 7u);
        float baseY = sandHeight(x, z);

        setMat(shade, shade * 0.92f, shade * 0.80f, 6.0f);
        glPushMatrix();
        glTranslatef(x, baseY + s * 0.25f, z);
        glScalef(1.1f, 0.7f, 1.0f);
        glutSolidSphere(s, 6, 4);
        glPopMatrix();
    }
}

void buildDecorList() {
    if (g_decorList) return;
    g_decorList = glGenLists(1);
    glNewList(g_decorList, GL_COMPILE);

    drawGravel();

    // Coral clumps distributed along left & right reef flanks (clear of tunnel)
    drawCoral( -8.2f, -12.2f, 1.45f, 0.90f, 0.35f, 0.55f, 11u); // pink
    drawCoral( -7.8f,  -4.2f, 1.15f, 0.55f, 0.30f, 0.82f, 23u); // purple
    drawCoral( -9.5f,   3.0f, 1.50f, 0.95f, 0.68f, 0.22f, 37u); // orange-gold
    drawCoral( -8.8f,   9.0f, 1.20f, 0.30f, 0.72f, 0.90f, 51u); // cyan
    drawCoral(-10.2f,  16.5f, 1.40f, 0.92f, 0.42f, 0.35f, 67u); // coral red

    drawCoral(  8.5f, -11.8f, 1.40f, 0.30f, 0.72f, 0.90f, 79u); // cyan
    drawCoral(  8.2f,  -1.5f, 1.25f, 0.92f, 0.40f, 0.58f, 83u); // pink
    drawCoral(  9.8f,   5.2f, 1.55f, 0.95f, 0.72f, 0.20f, 97u); // yellow-orange
    drawCoral(  8.8f,  12.2f, 1.15f, 0.58f, 0.32f, 0.85f, 109u);// purple
    drawCoral( 10.5f,  17.5f, 1.45f, 0.35f, 0.82f, 0.60f, 127u);// seafoam

    // Driftwood formations on both sides
    drawDriftwood(-11.2f, -1.2f,  15.0f);
    drawDriftwood( 13.5f, -7.2f, -25.0f);

    // Sunken shipwreck visible from the right-hand tunnel glass
    drawShipwreck(12.2f, 8.8f);

    // Starfish close to the glass curbs and flanking reef shelves
    drawStarfish(-5.8f,  -7.0f, 0.62f,  20.0f);
    drawStarfish(-6.0f,   3.5f, 0.54f, -35.0f);
    drawStarfish(-6.4f,  12.5f, 0.58f,  60.0f);
    drawStarfish( 5.9f, -10.5f, 0.60f, -18.0f);
    drawStarfish( 5.7f,  -0.5f, 0.52f,  42.0f);
    drawStarfish( 6.2f,   6.8f, 0.56f, -55.0f);
    drawStarfish( 6.0f,  15.0f, 0.55f,  25.0f);

    // Shells scattered on sand surface along both flanks
    drawShell(-5.6f, -14.0f, 0.38f, 0.95f, 0.88f, 0.80f);
    drawShell(-6.2f,  -2.5f, 0.32f, 0.95f, 0.75f, 0.80f);
    drawShell(-5.8f,   8.0f, 0.36f, 0.90f, 0.85f, 0.70f);
    drawShell(-6.5f,  18.0f, 0.40f, 0.85f, 0.80f, 0.92f);
    drawShell( 5.8f, -14.5f, 0.35f, 0.95f, 0.90f, 0.85f);
    drawShell( 6.0f,  -4.5f, 0.32f, 0.92f, 0.82f, 0.76f);
    drawShell( 5.6f,   3.2f, 0.38f, 0.96f, 0.86f, 0.82f);
    drawShell( 6.3f,  11.0f, 0.34f, 0.88f, 0.84f, 0.90f);
    drawShell( 5.9f,  19.0f, 0.38f, 0.94f, 0.88f, 0.78f);
    drawShell( 0.0f, -25.2f, 0.42f, 0.95f, 0.90f, 0.85f);

    glEndList();
}

} // namespace

void initDecor() {
    buildDecorList();
}

void drawDecor() {
    if (!g_decorList) buildDecorList();

    glPushAttrib(GL_LIGHTING_BIT | GL_CURRENT_BIT);
    glCallList(g_decorList);
    glPopAttrib();
}
