#include "room.h"
#include <GL/freeglut.h>
#include "common.h"

namespace {

const float X0 = -30.0f, X1 = 30.0f;
const float Z0 = -26.0f, Z1 = 26.0f;
const float FLOOR = -6.0f, CEIL = 26.0f;

// Colour that blends from night to day using dayFactor.
void dayNightColor(float dr, float dg, float db, float nr, float ng, float nb) {
    glColor3f(mixf(nr, dr, dayFactor), mixf(ng, dg, dayFactor), mixf(nb, db, dayFactor));
}

void quad4(float x1, float y1, float z1,
           float x2, float y2, float z2,
           float x3, float y3, float z3,
           float x4, float y4, float z4) {
    glBegin(GL_QUADS);
    glVertex3f(x1, y1, z1); glVertex3f(x2, y2, z2);
    glVertex3f(x3, y3, z3); glVertex3f(x4, y4, z4);
    glEnd();
}

void box(float x0, float x1, float y0, float y1, float z0, float z1) {
    glBegin(GL_QUADS);
    glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y0, z1); glVertex3f(x0, y0, z1);
    glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y1, z0); glVertex3f(x0, y1, z0);
    glVertex3f(x1, y0, z0); glVertex3f(x1, y0, z1); glVertex3f(x1, y1, z1); glVertex3f(x1, y1, z0);
    glVertex3f(x0, y0, z0); glVertex3f(x0, y0, z1); glVertex3f(x0, y1, z1); glVertex3f(x0, y1, z0);
    glEnd();
}

// Vertical gradient quad: top colour and bottom colour (used for the sky).
void gradientQuadX(float x, float yBot, float yTop, float zA, float zB,
                   const float top[3], const float bot[3]) {
    glBegin(GL_QUADS);
    glColor3fv(bot); glVertex3f(x, yBot, zA);
    glColor3fv(bot); glVertex3f(x, yBot, zB);
    glColor3fv(top); glVertex3f(x, yTop, zB);
    glColor3fv(top); glVertex3f(x, yTop, zA);
    glEnd();
}

void drawFeatureWall() {
    // Base wall
    dayNightColor(0.86f, 0.80f, 0.70f, 0.12f, 0.12f, 0.16f);
    quad4(X0, FLOOR, Z0 + 0.01f, X1, FLOOR, Z0 + 0.01f, X1, CEIL, Z0 + 0.01f, X0, CEIL, Z0 + 0.01f);

    // Vertical walnut slats in two tones
    for (int i = 0; i < 30; i++) {
        float xa = X0 + i * 2.0f + 0.15f;
        float xb = xa + 1.6f;
        if (i % 2 == 0) dayNightColor(0.40f, 0.26f, 0.16f, 0.08f, 0.06f, 0.05f);
        else            dayNightColor(0.33f, 0.21f, 0.13f, 0.06f, 0.05f, 0.04f);
        quad4(xa, FLOOR + 0.6f, Z0 + 0.03f, xb, FLOOR + 0.6f, Z0 + 0.03f,
              xb, CEIL - 6.0f, Z0 + 0.03f, xa, CEIL - 6.0f, Z0 + 0.03f);
    }
}

void drawWindowLeftWall() {
    // Left wall base
    dayNightColor(0.86f, 0.80f, 0.70f, 0.12f, 0.12f, 0.16f);
    quad4(X0 + 0.01f, FLOOR, Z0, X0 + 0.01f, FLOOR, Z1,
          X0 + 0.01f, CEIL, Z1, X0 + 0.01f, CEIL, Z0);

    // Window: sky gradient, day bright, night dark blue
    const float wz0 = -14.0f, wz1 = -2.0f, wy0 = 6.0f, wy1 = 18.0f;
    const float dayTop[3] = { 0.55f, 0.78f, 1.00f }, dayBot[3] = { 0.85f, 0.94f, 1.00f };
    const float nightTop[3] = { 0.03f, 0.05f, 0.14f }, nightBot[3] = { 0.08f, 0.12f, 0.25f };
    float top[3], bot[3];
    for (int k = 0; k < 3; k++) {
        top[k] = mixf(nightTop[k], dayTop[k], dayFactor);
        bot[k] = mixf(nightBot[k], dayBot[k], dayFactor);
    }
    gradientQuadX(X0 + 0.05f, wy0, wy1, wz0, wz1, top, bot);

    // Frame
    dayNightColor(0.92f, 0.92f, 0.90f, 0.20f, 0.20f, 0.22f);
    box(X0, X0 + 0.4f, wy1, wy1 + 0.4f, wz0 - 0.4f, wz1 + 0.4f);   // top
    box(X0, X0 + 0.4f, wy0 - 0.4f, wy0, wz0 - 0.4f, wz1 + 0.4f);   // bottom
    box(X0, X0 + 0.4f, wy0, wy1, wz0 - 0.4f, wz0);                 // left
    box(X0, X0 + 0.4f, wy0, wy1, wz1, wz1 + 0.4f);                 // right
    box(X0, X0 + 0.4f, wy0, wy1, (wz0 + wz1) * 0.5f - 0.1f, (wz0 + wz1) * 0.5f + 0.1f); // mullion
}

void drawRightWall() {
    dayNightColor(0.86f, 0.80f, 0.70f, 0.12f, 0.12f, 0.16f);
    quad4(X1 - 0.01f, FLOOR, Z0, X1 - 0.01f, FLOOR, Z1,
          X1 - 0.01f, CEIL, Z1, X1 - 0.01f, CEIL, Z0);
}

void drawFloor() {
    const float planks = 4.0f;
    int n = (int)((X1 - X0) / planks);
    for (int i = 0; i < n; i++) {
        float x0 = X0 + i * planks;
        if (i % 2 == 0) dayNightColor(0.56f, 0.37f, 0.21f, 0.10f, 0.07f, 0.05f);
        else            dayNightColor(0.50f, 0.32f, 0.18f, 0.09f, 0.06f, 0.04f);
        quad4(x0, FLOOR, Z0, x0 + planks, FLOOR, Z0,
              x0 + planks, FLOOR, Z1, x0, FLOOR, Z1);
    }
}

void drawCeilingAndLights() {
    dayNightColor(0.95f, 0.94f, 0.92f, 0.10f, 0.10f, 0.14f);
    quad4(X0, CEIL, Z0, X1, CEIL, Z0, X1, CEIL, Z1, X0, CEIL, Z1);

    // Two recessed ceiling panels: white by day, warm amber by night
    dayNightColor(1.0f, 0.98f, 0.92f, 1.0f, 0.80f, 0.50f);
    quad4(-8.0f, CEIL - 0.05f, -3.0f, -2.0f, CEIL - 0.05f, -3.0f,
          -2.0f, CEIL - 0.05f,  3.0f, -8.0f, CEIL - 0.05f,  3.0f);
    quad4( 2.0f, CEIL - 0.05f, -3.0f,  8.0f, CEIL - 0.05f, -3.0f,
           8.0f, CEIL - 0.05f,  3.0f,  2.0f, CEIL - 0.05f,  3.0f);
}

void drawSkirting() {
    dayNightColor(0.62f, 0.52f, 0.40f, 0.06f, 0.05f, 0.04f);
    box(X0, X1, FLOOR, FLOOR + 0.6f, Z0, Z0 + 0.3f);     // back
    box(X0, X0 + 0.3f, FLOOR, FLOOR + 0.6f, Z0, Z1);     // left
}

void drawCabinet() {
    // Body
    dayNightColor(0.30f, 0.19f, 0.11f, 0.06f, 0.05f, 0.04f);
    box(-11.0f, 11.0f, FLOOR, -0.8f, -8.0f, 8.0f);

    // Top slab: the tank sits on this at y = 0
    dayNightColor(0.46f, 0.30f, 0.18f, 0.10f, 0.07f, 0.05f);
    box(-11.4f, 11.4f, -0.8f, 0.0f, -8.4f, 8.4f);

    // Two front doors (slightly proud of the body)
    dayNightColor(0.36f, 0.23f, 0.14f, 0.08f, 0.06f, 0.05f);
    quad4(-10.6f, -5.6f, 8.05f, -0.4f, -5.6f, 8.05f, -0.4f, -1.4f, 8.05f, -10.6f, -1.4f, 8.05f);
    quad4( 0.4f,  -5.6f, 8.05f, 10.6f, -5.6f, 8.05f, 10.6f, -1.4f, 8.05f,  0.4f, -1.4f, 8.05f);

    // Brass handles
    dayNightColor(0.78f, 0.62f, 0.30f, 0.30f, 0.25f, 0.12f);
    box(-1.0f, -0.7f, -3.8f, -3.2f, 8.05f, 8.25f);
    box( 0.7f,  1.0f, -3.8f, -3.2f, 8.05f, 8.25f);
}

void drawTankRim() {
    // Thin charcoal rim along the top edge of the tank
    dayNightColor(0.13f, 0.12f, 0.11f, 0.04f, 0.04f, 0.05f);
    box(-10.5f, 10.5f, TANK_HEIGHT, TANK_HEIGHT + 0.5f, -7.9f, -7.4f);
    box(-10.5f, 10.5f, TANK_HEIGHT, TANK_HEIGHT + 0.5f,  7.4f,  7.9f);
    box(-10.5f, -10.0f, TANK_HEIGHT, TANK_HEIGHT + 0.5f, -7.9f, 7.9f);
    box( 10.0f,  10.5f, TANK_HEIGHT, TANK_HEIGHT + 0.5f, -7.9f, 7.9f);
}

} // namespace

void drawRoomBackdrop() {
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);

    drawFloor();
    drawFeatureWall();
    drawWindowLeftWall();
    drawRightWall();
    drawCeilingAndLights();
    drawSkirting();
    drawCabinet();
    drawTankRim();

    glPopAttrib();
}