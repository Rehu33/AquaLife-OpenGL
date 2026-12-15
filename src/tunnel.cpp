#include "shader_pipeline.h"
#include "tunnel.h"
#include "common.h"

#include <GL/freeglut.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace {

GLuint g_tunnelList   = 0;
GLuint g_backdropList = 0;

GLUquadric* tunnelQuadric() {
    static GLUquadric* q = nullptr;
    if (!q) {
        q = gluNewQuadric();
        gluQuadricNormals(q, GLU_SMOOTH);
    }
    return q;
}

void setMat(float r, float g, float b, float specVal, float shine,
            float emitR = 0.0f, float emitG = 0.0f, float emitB = 0.0f) {
    GLfloat diff[4] = { r, g, b, 1.0f };
    GLfloat spec[4] = { specVal, specVal, specVal, 1.0f };
    GLfloat emit[4] = { emitR, emitG, emitB, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, diff);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emit);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shine);
}

void drawBox(float x0, float x1, float y0, float y1, float z0, float z1) {
    glBegin(GL_QUADS);
    // +Y top
    glNormal3f(0.0f, 1.0f, 0.0f);
    glVertex3f(x0, y1, z1); glVertex3f(x1, y1, z1);
    glVertex3f(x1, y1, z0); glVertex3f(x0, y1, z0);
    // -Y bottom
    glNormal3f(0.0f, -1.0f, 0.0f);
    glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0);
    glVertex3f(x1, y0, z1); glVertex3f(x0, y0, z1);
    // +Z front
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1);
    glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    // -Z back
    glNormal3f(0.0f, 0.0f, -1.0f);
    glVertex3f(x1, y0, z0); glVertex3f(x0, y0, z0);
    glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0);
    // +X right
    glNormal3f(1.0f, 0.0f, 0.0f);
    glVertex3f(x1, y0, z1); glVertex3f(x1, y0, z0);
    glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1);
    // -X left
    glNormal3f(-1.0f, 0.0f, 0.0f);
    glVertex3f(x0, y0, z0); glVertex3f(x0, y0, z1);
    glVertex3f(x0, y1, z1); glVertex3f(x0, y1, z0);
    glEnd();
}

void drawCylinderZ(float x, float y, float z0, float z1, float radius, int slices) {
    glPushMatrix();
    glTranslatef(x, y, z0);
    gluCylinder(tunnelQuadric(), radius, radius, z1 - z0, slices, 1);
    glPopMatrix();
}

void drawCylinderY(float x, float y0, float y1, float z, float radius, int slices) {
    glPushMatrix();
    glTranslatef(x, y0, z);
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluCylinder(tunnelQuadric(), radius, radius, y1 - y0, slices, 1);
    glPopMatrix();
}

void buildWalkwayAndCurbs() {
    const float halfLen = TUNNEL_HALF_LEN + 2.5f; // includes entrance/exit vestibules
    const float walkHalfW = TUNNEL_RADIUS - 0.25f;

    // Concrete foundation skirt extending below the seabed so tunnel never floats
    setMat(0.16f, 0.18f, 0.21f, 0.08f, 8.0f);
    drawBox(-TUNNEL_RADIUS - 0.45f, TUNNEL_RADIUS + 0.45f,
            -1.60f, -0.02f, -halfLen, halfLen);

    // Tiled non-slip walkway floor at y = 0
    const int nx = 8;
    const int nz = 49;
    const float dx = (2.0f * walkHalfW) / nx;
    const float dz = (2.0f * halfLen) / nz;

    glBegin(GL_QUADS);
    glNormal3f(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < nx; ++i) {
        float x0 = -walkHalfW + i * dx;
        float x1 = x0 + dx;
        for (int j = 0; j < nz; ++j) {
            float z0 = -halfLen + j * dz;
            float z1 = z0 + dz;

            bool alt = ((i + j) % 2 == 0);
            if (alt) setMat(0.22f, 0.25f, 0.29f, 0.18f, 24.0f);
            else     setMat(0.18f, 0.21f, 0.25f, 0.15f, 20.0f);

            glVertex3f(x0, 0.0f, z1);
            glVertex3f(x1, 0.0f, z1);
            glVertex3f(x1, 0.0f, z0);
            glVertex3f(x0, 0.0f, z0);
        }
    }
    glEnd();

    // Subtle center walkway guide strip
    setMat(0.32f, 0.36f, 0.42f, 0.20f, 24.0f);
    drawBox(-0.10f, 0.10f, 0.0f, 0.008f, -halfLen + 0.3f, halfLen - 0.3f);

    // Side stone/concrete curbs supporting the semicircular glass arch
    setMat(0.24f, 0.27f, 0.31f, 0.14f, 16.0f);
    drawBox(-TUNNEL_RADIUS - 0.35f, -walkHalfW, 0.0f, TUNNEL_CURB_H, -TUNNEL_HALF_LEN, TUNNEL_HALF_LEN);
    drawBox( walkHalfW,  TUNNEL_RADIUS + 0.35f, 0.0f, TUNNEL_CURB_H, -TUNNEL_HALF_LEN, TUNNEL_HALF_LEN);

    // Recessed emissive floor guide strips along both curbs
    setMat(0.20f, 0.72f, 0.85f, 0.40f, 32.0f, 0.16f, 0.55f, 0.68f);
    drawBox(-walkHalfW + 0.10f, -walkHalfW + 0.22f, 0.0f, 0.015f, -TUNNEL_HALF_LEN, TUNNEL_HALF_LEN);
    drawBox( walkHalfW - 0.22f,  walkHalfW - 0.10f, 0.0f, 0.015f, -TUNNEL_HALF_LEN, TUNNEL_HALF_LEN);
}

void buildArchRib(float zCenter, float rIn, float rOut, float halfThickZ) {
    const int segs = 24;
    const float zA = zCenter - halfThickZ;
    const float zB = zCenter + halfThickZ;

    for (int i = 0; i < segs; ++i) {
        float t0 = static_cast<float>(M_PI) * i / segs;
        float t1 = static_cast<float>(M_PI) * (i + 1) / segs;

        float c0 = std::cos(t0), s0 = std::sin(t0);
        float c1 = std::cos(t1), s1 = std::sin(t1);

        float ix0 = rIn * c0,  iy0 = TUNNEL_CURB_H + rIn * s0;
        float ix1 = rIn * c1,  iy1 = TUNNEL_CURB_H + rIn * s1;
        float ox0 = rOut * c0, oy0 = TUNNEL_CURB_H + rOut * s0;
        float ox1 = rOut * c1, oy1 = TUNNEL_CURB_H + rOut * s1;

        glBegin(GL_QUADS);
        // Inner arch face (pointing inward toward tunnel axis)
        glNormal3f(-c0, -s0, 0.0f); glVertex3f(ix0, iy0, zB);
        glNormal3f(-c1, -s1, 0.0f); glVertex3f(ix1, iy1, zB);
        glNormal3f(-c1, -s1, 0.0f); glVertex3f(ix1, iy1, zA);
        glNormal3f(-c0, -s0, 0.0f); glVertex3f(ix0, iy0, zA);

        // Outer arch face (pointing outward into ocean)
        glNormal3f(c0, s0, 0.0f); glVertex3f(ox0, oy0, zA);
        glNormal3f(c1, s1, 0.0f); glVertex3f(ox1, oy1, zA);
        glNormal3f(c1, s1, 0.0f); glVertex3f(ox1, oy1, zB);
        glNormal3f(c0, s0, 0.0f); glVertex3f(ox0, oy0, zB);

        // Front face (+Z)
        glNormal3f(0.0f, 0.0f, 1.0f);
        glVertex3f(ix0, iy0, zB); glVertex3f(ox0, oy0, zB);
        glVertex3f(ox1, oy1, zB); glVertex3f(ix1, iy1, zB);

        // Back face (-Z)
        glNormal3f(0.0f, 0.0f, -1.0f);
        glVertex3f(ox0, oy0, zA); glVertex3f(ix0, iy0, zA);
        glVertex3f(ix1, iy1, zA); glVertex3f(ox1, oy1, zA);
        glEnd();
    }
}

void buildStringer(float thetaDeg, float rIn, float rOut, float halfArcRad) {
    float tMid = thetaDeg * static_cast<float>(M_PI) / 180.0f;
    float t0 = tMid - halfArcRad;
    float t1 = tMid + halfArcRad;

    float c0 = std::cos(t0), s0 = std::sin(t0);
    float c1 = std::cos(t1), s1 = std::sin(t1);
    float cm = std::cos(tMid), sm = std::sin(tMid);

    float ix0 = rIn * c0,  iy0 = TUNNEL_CURB_H + rIn * s0;
    float ix1 = rIn * c1,  iy1 = TUNNEL_CURB_H + rIn * s1;
    float ox0 = rOut * c0, oy0 = TUNNEL_CURB_H + rOut * s0;
    float ox1 = rOut * c1, oy1 = TUNNEL_CURB_H + rOut * s1;

    const float z0 = -TUNNEL_HALF_LEN;
    const float z1 =  TUNNEL_HALF_LEN;

    glBegin(GL_QUADS);
    // Inner face
    glNormal3f(-cm, -sm, 0.0f);
    glVertex3f(ix0, iy0, z1); glVertex3f(ix1, iy1, z1);
    glVertex3f(ix1, iy1, z0); glVertex3f(ix0, iy0, z0);
    // Outer face
    glNormal3f(cm, sm, 0.0f);
    glVertex3f(ox0, oy0, z0); glVertex3f(ox1, oy1, z0);
    glVertex3f(ox1, oy1, z1); glVertex3f(ox0, oy0, z1);
    // Side faces
    glNormal3f(s0, -c0, 0.0f);
    glVertex3f(ix0, iy0, z0); glVertex3f(ox0, oy0, z0);
    glVertex3f(ox0, oy0, z1); glVertex3f(ix0, iy0, z1);

    glNormal3f(-s1, c1, 0.0f);
    glVertex3f(ox1, oy1, z0); glVertex3f(ix1, iy1, z0);
    glVertex3f(ix1, iy1, z1); glVertex3f(ox1, oy1, z1);
    glEnd();
}

void buildRibsStringersAndHandrails() {
    // Dark brushed-steel arch ribs every 4.0 units
    setMat(0.20f, 0.23f, 0.27f, 0.55f, 48.0f);
    const int ribCount = 12;
    for (int i = 0; i < ribCount; ++i) {
        float z = -TUNNEL_HALF_LEN + i * (TUNNEL_LENGTH / (ribCount - 1));
        buildArchRib(z, TUNNEL_RADIUS, TUNNEL_RADIUS + 0.18f, 0.11f);
    }

    // 5 longitudinal structural steel stringers along the arch
    const float stringerAngles[5] = { 24.0f, 57.0f, 90.0f, 123.0f, 156.0f };
    for (float ang : stringerAngles) {
        buildStringer(ang, TUNNEL_RADIUS + 0.06f, TUNNEL_RADIUS + 0.16f, 0.015f);
    }

    // Brushed stainless handrails along both sides of the walkway
    setMat(0.68f, 0.72f, 0.78f, 0.85f, 80.0f);
    const float railX = TUNNEL_WALK_MAX_X + 0.30f; // 3.55
    const float railY = 0.96f;
    drawCylinderZ(-railX, railY, -TUNNEL_HALF_LEN, TUNNEL_HALF_LEN, 0.045f, 10);
    drawCylinderZ( railX, railY, -TUNNEL_HALF_LEN, TUNNEL_HALF_LEN, 0.045f, 10);
    // Lower safety mid-rail
    drawCylinderZ(-railX, railY * 0.55f, -TUNNEL_HALF_LEN, TUNNEL_HALF_LEN, 0.028f, 8);
    drawCylinderZ( railX, railY * 0.55f, -TUNNEL_HALF_LEN, TUNNEL_HALF_LEN, 0.028f, 8);

    // Vertical stanchions aligned with ribs
    for (int i = 0; i < ribCount; ++i) {
        float z = -TUNNEL_HALF_LEN + i * (TUNNEL_LENGTH / (ribCount - 1));
        drawCylinderY(-railX, 0.0f, railY, z, 0.040f, 8);
        drawCylinderY( railX, 0.0f, railY, z, 0.040f, 8);
    }
}

void buildPortalEnd(float zInner, float zOuter) {
    float zMin = std::min(zInner, zOuter);
    float zMax = std::max(zInner, zOuter);
    const float frameHalfW = TUNNEL_RADIUS + 1.05f;
    const float frameTopY  = TUNNEL_CURB_H + TUNNEL_RADIUS + 0.85f;
    const float archR      = TUNNEL_RADIUS + 0.18f;

    // Architectural stone/concrete portal bulkhead with semicircular arch opening
    setMat(0.22f, 0.25f, 0.29f, 0.18f, 18.0f);

    // Left and right solid portal piers up to curb height
    drawBox(-frameHalfW, -TUNNEL_RADIUS, -1.60f, TUNNEL_CURB_H, zMin, zMax);
    drawBox( TUNNEL_RADIUS,  frameHalfW, -1.60f, TUNNEL_CURB_H, zMin, zMax);

    // Vestibule side walls & top roof slab enclosing the portal corridor
    drawBox(-frameHalfW, -TUNNEL_RADIUS + 0.25f, 0.0f, frameTopY, zMin, zMax);
    drawBox( TUNNEL_RADIUS - 0.25f, frameHalfW,  0.0f, frameTopY, zMin, zMax);
    drawBox(-frameHalfW, frameHalfW, TUNNEL_CURB_H + archR, frameTopY, zMin, zMax);

    // Spandrel arch-to-rectangle fill on both front and back faces of bulkhead
    const int segs = 24;
    for (int i = 0; i < segs; ++i) {
        float t0 = static_cast<float>(M_PI) * i / segs;
        float t1 = static_cast<float>(M_PI) * (i + 1) / segs;

        float ax0 = archR * std::cos(t0), ay0 = TUNNEL_CURB_H + archR * std::sin(t0);
        float ax1 = archR * std::cos(t1), ay1 = TUNNEL_CURB_H + archR * std::sin(t1);

        // Project ray from arch center to outer rectangular frame
        auto outerPoint = [&](float c, float s, float& ox, float& oy) {
            float sx = (std::fabs(c) > 1e-4f) ? (frameHalfW / std::fabs(c)) : 1e6f;
            float sy = (s > 1e-4f) ? ((frameTopY - TUNNEL_CURB_H) / s) : 1e6f;
            float scale = std::min(sx, sy);
            ox = c * scale;
            oy = TUNNEL_CURB_H + s * scale;
        };
        float ox0, oy0, ox1, oy1;
        outerPoint(std::cos(t0), std::sin(t0), ox0, oy0);
        outerPoint(std::cos(t1), std::sin(t1), ox1, oy1);

        glBegin(GL_QUADS);
        // Outer portal face
        float nzOut = (zOuter > zInner) ? 1.0f : -1.0f;
        glNormal3f(0.0f, 0.0f, nzOut);
        glVertex3f(ax0, ay0, zOuter); glVertex3f(ox0, oy0, zOuter);
        glVertex3f(ox1, oy1, zOuter); glVertex3f(ax1, ay1, zOuter);

        // Inner portal face
        glNormal3f(0.0f, 0.0f, -nzOut);
        glVertex3f(ox0, oy0, zInner); glVertex3f(ax0, ay0, zInner);
        glVertex3f(ax1, ay1, zInner); glVertex3f(ox1, oy1, zInner);

        // Inner arch soffit lining the vestibule ceiling
        glNormal3f(-std::cos((t0 + t1) * 0.5f), -std::sin((t0 + t1) * 0.5f), 0.0f);
        glVertex3f(ax0, ay0, zMin); glVertex3f(ax0, ay0, zMax);
        glVertex3f(ax1, ay1, zMax); glVertex3f(ax1, ay1, zMin);
        glEnd();
    }

    // Metallic portal trim arch and recessed vestibule lighting panel
    setMat(0.38f, 0.42f, 0.48f, 0.65f, 64.0f);
    buildArchRib(zInner, TUNNEL_RADIUS - 0.02f, archR + 0.08f, 0.14f);

    // Subtle warm ceiling light bar inside portal vestibule
    setMat(0.95f, 0.90f, 0.78f, 0.2f, 10.0f, 0.55f, 0.50f, 0.38f);
    drawBox(-1.6f, 1.6f, TUNNEL_CURB_H + archR - 0.12f, TUNNEL_CURB_H + archR - 0.04f,
            zMin + 0.5f, zMax - 0.5f);
}

void buildBackdropList() {
    if (g_backdropList) return;
    g_backdropList = glGenLists(1);
    glNewList(g_backdropList, GL_COMPILE);

    const float hw = OCEAN_WIDTH * 0.5f;
    const float hd = OCEAN_DEPTH * 0.5f;

    // Deep seabed perimeter rock wall skirting the oceanarium edge so distant
    // overview angles blend seamlessly into underwater fog.
    setMat(0.16f, 0.24f, 0.30f, 0.05f, 4.0f);
    const float rimBot = -3.8f;
    const float rimTop =  2.2f;
    const float thick  =  1.5f;

    drawBox(-hw - thick, -hw, rimBot, rimTop, -hd - thick, hd + thick);
    drawBox( hw, hw + thick,  rimBot, rimTop, -hd - thick, hd + thick);
    drawBox(-hw, hw,          rimBot, rimTop, -hd - thick, -hd);
    drawBox(-hw, hw,          rimBot, rimTop,  hd, hd + thick);

    glEndList();
}

struct GlassPatch {
    int bay;
    int side; // 0 = right (+X, theta 0..PI/2), 1 = left (-X, theta PI/2..PI)
    float distSq;
};

} // namespace

void initTunnel() {
    if (!g_tunnelList) {
        g_tunnelList = glGenLists(1);
        glNewList(g_tunnelList, GL_COMPILE);

        buildWalkwayAndCurbs();
        buildRibsStringersAndHandrails();
        buildPortalEnd( TUNNEL_HALF_LEN,  TUNNEL_HALF_LEN + 2.5f);
        buildPortalEnd(-TUNNEL_HALF_LEN, -TUNNEL_HALF_LEN - 2.5f);

        // Reset emission state before ending display list
        GLfloat noEmit[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, noEmit);

        glEndList();
    }
    buildBackdropList();
}

void drawTunnelStructure() {
    if (!g_tunnelList) initTunnel();

    glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
    glEnable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);

    glCallList(g_tunnelList);

    glPopAttrib();
}

void drawTunnelGlass(float camX, float camY, float camZ) {
    glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_DEPTH_BUFFER_BIT |
                 GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);

    glEnable(GL_LIGHTING);
    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    GLfloat glassSpec[4] = { 0.85f, 0.95f, 1.0f, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, glassSpec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 96.0f);

    const int bays = 22;
    const int halfAngSteps = 12; // 12 per side = 24 around semicircular arch
    const float bayLen = TUNNEL_LENGTH / bays;
    const float rGlass = TUNNEL_RADIUS + 0.04f;

    // Sort 44 curved glass patches back-to-front relative to the camera
    std::vector<GlassPatch> patches;
    patches.reserve(bays * 2);

    for (int b = 0; b < bays; ++b) {
        float zMid = -TUNNEL_HALF_LEN + (b + 0.5f) * bayLen;
        for (int side = 0; side < 2; ++side) {
            float cx = (side == 0) ? (rGlass * 0.65f) : (-rGlass * 0.65f);
            float cy = TUNNEL_CURB_H + rGlass * 0.65f;
            float dx = camX - cx;
            float dy = camY - cy;
            float dz = camZ - zMid;
            patches.push_back({ b, side, dx * dx + dy * dy + dz * dz });
        }
    }

    std::sort(patches.begin(), patches.end(),
              [](const GlassPatch& a, const GlassPatch& b) {
                  return a.distSq > b.distSq;
              });

    const float gr = mixf(0.30f, 0.58f, dayFactor);
    const float gg = mixf(0.55f, 0.86f, dayFactor);
    const float gb = mixf(0.78f, 0.98f, dayFactor);

    const bool useGlassShader = beginTunnelGlassShader();

    for (const GlassPatch& p : patches) {
        float z0 = -TUNNEL_HALF_LEN + p.bay * bayLen;
        float z1 = z0 + bayLen;
        float tStart = (p.side == 0) ? 0.0f : static_cast<float>(M_PI) * 0.5f;
        float tEnd   = (p.side == 0) ? static_cast<float>(M_PI) * 0.5f : static_cast<float>(M_PI);

        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= halfAngSteps; ++i) {
            float theta = tStart + (tEnd - tStart) * i / halfAngSteps;
            float ct = std::cos(theta);
            float st = std::sin(theta);
            float x  = rGlass * ct;
            float y  = TUNNEL_CURB_H + rGlass * st;

            // Subtle Fresnel-like grazing angle alpha modulation
            auto setVertex = [&](float z) {
                float vx = camX - x;
                float vy = camY - y;
                float vz = camZ - z;
                float vlen = std::sqrt(vx * vx + vy * vy + vz * vz);
                float ndotv = (vlen > 1e-4f) ? std::fabs((ct * vx + st * vy) / vlen) : 1.0f;
                float fresnel = (1.0f - ndotv) * (1.0f - ndotv);
                float alpha = 0.09f + 0.18f * fresnel;

                glColor4f(gr, gg, gb, alpha);
                glNormal3f(ct, st, 0.0f);
                glVertex3f(x, y, z);
            };

            setVertex(z0);
            setVertex(z1);
        }
        glEnd();
    }

    if (useGlassShader) {
        endShader();
    }

    glDisable(GL_COLOR_MATERIAL);
    glPopAttrib();
}

void drawOceanariumBackdrop() {
    if (!g_backdropList) buildBackdropList();

    glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_LIGHTING);
    glDepthMask(GL_TRUE);
    glCallList(g_backdropList);
    glPopAttrib();
}
