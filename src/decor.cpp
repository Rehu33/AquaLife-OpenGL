#include "decor.h"
#include <GL/freeglut.h>
#include <cmath>
#include "common.h"

namespace {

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
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, c);
    glMaterialfv(GL_FRONT, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT, GL_SHININESS, shine);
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

    for (int i = 0; i < 3; i++) {
        glPushMatrix();
        glRotatef(i * 120.0f + 40.0f * hash01(seed + i), 0.0f, 1.0f, 0.0f);
        glRotatef(25.0f + 20.0f * hash01(seed * 7u + i), 1.0f, 0.0f, 0.0f);
        coralBranch(len * 0.7f, rad * 0.72f, depth - 1, seed * 3u + i + 1u);
        glPopMatrix();
    }
}

void drawCoral(float x, float z, float scale, float r, float g, float b, unsigned int seed) {
    glPushMatrix();
    glTranslatef(x, 0.0f, z);
    glScalef(scale, scale, scale);
    setMat(r, g, b, 6.0f);
    coralBranch(1.0f, 0.12f, 3, seed);
    glPopMatrix();
}

// One cylindrical piece of wood. Axis is +Z before yaw and pitch.
void drawLog(float x, float y, float z, float len, float r0, float r1,
             float pitch, float yaw) {
    glPushMatrix();
    glTranslatef(x, y, z);
    glRotatef(yaw, 0.0f, 1.0f, 0.0f);
    glRotatef(pitch, 1.0f, 0.0f, 0.0f);
    gluCylinder(quadric(), r0, r1, len, 10, 1);
    glPopMatrix();
}

void drawDriftwood(float x, float z) {
    setMat(0.38f, 0.27f, 0.17f, 4.0f);
    drawLog(x, 0.3f, z, 5.0f, 0.45f, 0.30f, 0.0f, 90.0f);          // main trunk along X
    drawLog(x + 1.5f, 0.3f, z, 2.5f, 0.30f, 0.16f, -55.0f, 60.0f); // rising branch
    drawLog(x - 1.0f, 0.3f, z, 2.0f, 0.25f, 0.14f, -35.0f, -70.0f);
}

void drawShipwreck(float x, float z) {
    glPushMatrix();
    glTranslatef(x, 0.0f, z);
    glRotatef(-15.0f, 0.0f, 1.0f, 0.0f);

    setMat(0.32f, 0.23f, 0.14f, 4.0f);
    // Hull
    glPushMatrix();
    glTranslatef(0.0f, 0.5f, 0.0f);
    glScalef(4.0f, 1.0f, 1.8f);
    glutSolidCube(1.0);
    glPopMatrix();
    // Cabin on deck
    glPushMatrix();
    glTranslatef(-0.8f, 1.3f, 0.0f);
    glScalef(1.8f, 0.8f, 1.2f);
    glutSolidCube(1.0);
    glPopMatrix();
    // Mast
    glPushMatrix();
    glTranslatef(0.8f, 1.0f, 0.0f);
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluCylinder(quadric(), 0.06f, 0.04f, 2.4f, 6, 1);
    glPopMatrix();
    // Algae patch
    setMat(0.20f, 0.45f, 0.25f, 4.0f);
    glPushMatrix();
    glTranslatef(-0.4f, 0.9f, 0.5f);
    glScalef(1.2f, 0.2f, 0.6f);
    glutSolidSphere(0.5, 8, 6);
    glPopMatrix();

    glPopMatrix();
}

void drawStarfish(float x, float z, float size, float yaw) {
    setMat(0.95f, 0.45f, 0.15f, 6.0f);
    glPushMatrix();
    glTranslatef(x, 0.12f, z);
    glRotatef(yaw, 0.0f, 1.0f, 0.0f);
    glNormal3f(0.0f, 1.0f, 0.0f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(0.0f, 0.0f, 0.0f);
    for (int i = 0; i <= 10; i++) {
        float a = i * (2.0f * (float)M_PI / 10.0f);
        float r = (i % 2 == 0) ? size : size * 0.42f;   // even = arm tip
        glVertex3f(r * std::cos(a), 0.0f, r * std::sin(a));
    }
    glEnd();
    glPopMatrix();
}

void drawShell(float x, float z, float s, float r, float g, float b) {
    setMat(r, g, b, 30.0f);
    glPushMatrix();
    glTranslatef(x, 0.08f * s, z);
    glScalef(s, s * 0.5f, s * 0.8f);
    glutSolidSphere(0.5, 8, 6);
    glPopMatrix();
}

void drawGravel() {
    for (unsigned int i = 0; i < 160; i++) {
        float x = (hash01(i * 3u + 1u) - 0.5f) * TANK_WIDTH * 0.95f;
        float z = (hash01(i * 3u + 2u) - 0.5f) * TANK_DEPTH * 0.95f;
        float s = 0.12f + 0.12f * hash01(i * 3u + 3u);
        float shade = 0.50f + 0.25f * hash01(i * 5u + 7u);
        setMat(shade, shade * 0.92f, shade * 0.80f, 6.0f);
        glPushMatrix();
        glTranslatef(x, s * 0.4f, z);
        glutSolidSphere(s, 6, 4);
        glPopMatrix();
    }
}

} // namespace

void drawDecor() {
    drawGravel();

    // Coral clumps (colour, scale, seed)
    drawCoral(-5.0f, -5.0f, 1.4f, 0.90f, 0.35f, 0.55f, 11u);   // pink
    drawCoral(-5.5f,  4.5f, 1.1f, 0.55f, 0.30f, 0.80f, 23u);   // purple
    drawCoral( 5.0f, -3.5f, 1.5f, 0.95f, 0.70f, 0.20f, 37u);   // yellow-orange
    drawCoral( 5.5f,  4.5f, 1.0f, 0.30f, 0.70f, 0.90f, 51u);   // cyan-blue

    drawDriftwood(-1.5f, 2.0f);
    drawShipwreck(1.5f, -1.5f);

    drawStarfish(-2.5f, -3.0f, 0.6f,  20.0f);
    drawStarfish( 3.5f,  3.0f, 0.5f, -30.0f);
    drawStarfish(-7.0f,  0.5f, 0.55f, 60.0f);

    drawShell(-0.5f, -5.5f, 0.35f, 0.95f, 0.88f, 0.80f);
    drawShell( 0.5f, -5.8f, 0.30f, 0.95f, 0.75f, 0.80f);
    drawShell(-4.0f,  2.5f, 0.35f, 0.90f, 0.85f, 0.70f);
    drawShell( 6.5f,  0.5f, 0.30f, 0.85f, 0.80f, 0.90f);
    drawShell(-8.5f, -1.0f, 0.40f, 0.95f, 0.90f, 0.85f);
}