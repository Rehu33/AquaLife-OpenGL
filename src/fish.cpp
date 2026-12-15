#include "fish.h"
#include "environment.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

// Set to false if the scale texture causes problems.
static const bool USE_SCALE_TEXTURE = true;

// ---------- small helpers ----------

static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float smooth(float t) { t = clamp01(t); return t * t * (3.0f - 2.0f * t); }

static void setRGB(float* dst, float r, float g, float b) {
    dst[0] = r; dst[1] = g; dst[2] = b;
}

// Default look, individual species change what they need.
static FishSpecies baseSpecies() {
    FishSpecies s;
    setRGB(s.body,   0.6f, 0.7f, 0.9f);
    setRGB(s.belly,  0.9f, 0.92f, 0.95f);
    setRGB(s.fin,    0.7f, 0.78f, 0.9f);
    setRGB(s.accent, 0.2f, 0.3f, 0.6f);
    s.heightScale = 1.0f;
    s.widthScale = 1.0f;
    s.backStart = -0.2f;
    s.stripeCount = 0;
    s.stripeHalfWidth = 0.03f;
    s.lateralLine = false;
    s.tailFork = 0.3f;
    s.dorsalHeight = 0.55f;
    return s;
}

// ---------- species presets (original) ----------

FishSpecies speciesGoldfish() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   1.00f, 0.42f, 0.05f);
    setRGB(s.belly,  0.98f, 0.96f, 0.92f);
    setRGB(s.fin,    1.00f, 0.62f, 0.30f);
    setRGB(s.accent, 1.00f, 1.00f, 1.00f);
    s.backStart = -0.1f;
    s.stripeCount = 1;
    s.stripeHalfWidth = 0.14f;
    s.tailFork = 0.15f;
    s.dorsalHeight = 0.55f;
    return s;
}

FishSpecies speciesTallStriped() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.55f, 0.68f, 0.88f);
    setRGB(s.belly,  0.88f, 0.92f, 0.97f);
    setRGB(s.fin,    0.70f, 0.78f, 0.92f);
    setRGB(s.accent, 0.22f, 0.38f, 0.70f);
    s.heightScale = 1.35f;
    s.widthScale = 0.80f;
    s.backStart = -0.3f;
    s.stripeCount = 6;
    s.stripeHalfWidth = 0.028f;
    s.tailFork = 0.30f;
    s.dorsalHeight = 0.60f;
    return s;
}

FishSpecies speciesYellow() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.85f, 0.82f, 0.15f);
    setRGB(s.belly,  0.97f, 0.95f, 0.60f);
    setRGB(s.fin,    0.95f, 0.85f, 0.25f);
    s.heightScale = 0.85f;
    s.widthScale = 0.85f;
    s.tailFork = 0.30f;
    s.dorsalHeight = 0.40f;
    return s;
}

FishSpecies speciesRedLine() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.72f, 0.78f, 0.84f);
    setRGB(s.belly,  0.96f, 0.96f, 0.97f);
    setRGB(s.fin,    0.88f, 0.55f, 0.45f);
    setRGB(s.accent, 0.90f, 0.15f, 0.08f);
    s.heightScale = 0.80f;
    s.widthScale = 0.80f;
    s.lateralLine = true;
    s.tailFork = 0.35f;
    s.dorsalHeight = 0.45f;
    return s;
}

FishSpecies speciesRedBack() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.90f, 0.25f, 0.08f);
    setRGB(s.belly,  0.55f, 0.72f, 0.95f);
    setRGB(s.fin,    0.85f, 0.78f, 0.78f);
    s.backStart = 0.30f;
    s.tailFork = 0.30f;
    s.dorsalHeight = 0.60f;
    return s;
}

FishSpecies speciesBlueStriped() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.62f, 0.75f, 0.95f);
    setRGB(s.belly,  0.92f, 0.95f, 1.00f);
    setRGB(s.fin,    0.70f, 0.80f, 0.95f);
    setRGB(s.accent, 0.20f, 0.30f, 0.55f);
    s.heightScale = 1.05f;
    s.widthScale = 0.85f;
    s.stripeCount = 3;
    s.stripeHalfWidth = 0.035f;
    s.tailFork = 0.30f;
    s.dorsalHeight = 0.45f;
    return s;
}

FishSpecies speciesBlueYellowTail() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.22f, 0.42f, 0.92f);
    setRGB(s.belly,  0.72f, 0.82f, 0.96f);
    setRGB(s.fin,    0.95f, 0.85f, 0.20f);
    s.heightScale = 0.95f;
    s.widthScale = 0.90f;
    s.tailFork = 0.35f;
    s.dorsalHeight = 0.50f;
    return s;
}


// ---------- reference species (one copy each) ----------

// ---------- reference species (matched to the tank photo) ----------

FishSpecies speciesClownfish() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   1.00f, 0.42f, 0.05f);   // bright orange
    setRGB(s.belly,  1.00f, 0.50f, 0.10f);
    setRGB(s.fin,    1.00f, 0.48f, 0.08f);
    setRGB(s.accent, 1.00f, 1.00f, 1.00f);   // white bands
    s.heightScale = 1.00f;
    s.widthScale  = 0.95f;
    s.backStart   = -0.1f;
    s.stripeCount = 3;
    s.stripeHalfWidth = 0.07f;               // wider white bands
    s.tailFork    = 0.05f;                   // rounded tail
    s.dorsalHeight = 0.35f;
    return s;
}

FishSpecies speciesBlueTang() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.08f, 0.28f, 0.90f);   // royal blue
    setRGB(s.belly,  0.20f, 0.42f, 0.95f);
    setRGB(s.fin,    0.98f, 0.86f, 0.08f);   // bright yellow tail
    setRGB(s.accent, 0.02f, 0.02f, 0.06f);   // dark marking
    s.heightScale = 1.10f;
    s.widthScale  = 0.55f;                   // flattened body
    s.backStart   = -0.2f;
    s.lateralLine = true;
    s.tailFork    = 0.30f;
    s.dorsalHeight = 0.40f;
    return s;
}

FishSpecies speciesYellowTang() {
    FishSpecies s = baseSpecies();
    setRGB(s.body,   1.00f, 0.90f, 0.12f);   // solid bright yellow
    setRGB(s.belly,  1.00f, 0.92f, 0.25f);
    setRGB(s.fin,    1.00f, 0.92f, 0.18f);
    s.heightScale = 1.20f;
    s.widthScale  = 0.75f;
    s.backStart   = -0.3f;
    s.tailFork    = 0.20f;
    s.dorsalHeight = 0.55f;
    return s;
}

FishSpecies speciesMoorishIdol() {
    // Banner-style fish: black body, white band, yellow edging
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.04f, 0.04f, 0.05f);
    setRGB(s.belly,  0.96f, 0.96f, 0.96f);
    setRGB(s.fin,    0.04f, 0.04f, 0.05f);
    setRGB(s.accent, 1.00f, 0.88f, 0.20f);
    s.heightScale = 1.35f;
    s.widthScale  = 0.65f;
    s.backStart   = -0.4f;
    s.stripeCount = 4;
    s.stripeHalfWidth = 0.05f;
    s.tailFork    = 0.40f;
    s.dorsalHeight = 0.90f;
    return s;
}

FishSpecies speciesPurpleFairy() {
    // Small purple dottyback
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.55f, 0.15f, 0.85f);
    setRGB(s.belly,  0.70f, 0.30f, 0.90f);
    setRGB(s.fin,    0.75f, 0.35f, 0.95f);
    s.heightScale = 0.80f;
    s.widthScale  = 0.80f;
    s.backStart   = -0.2f;
    s.tailFork    = 0.30f;
    s.dorsalHeight = 0.45f;
    return s;
}

FishSpecies speciesBlueDamsel() {
    // Blue body with white bands
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.15f, 0.45f, 0.95f);
    setRGB(s.belly,  0.85f, 0.92f, 1.00f);
    setRGB(s.fin,    0.20f, 0.45f, 0.95f);
    setRGB(s.accent, 0.95f, 0.97f, 1.00f);
    s.heightScale = 0.85f;
    s.widthScale  = 0.85f;
    s.stripeCount = 3;
    s.stripeHalfWidth = 0.05f;
    s.tailFork    = 0.30f;
    s.dorsalHeight = 0.40f;
    return s;
}

FishSpecies speciesBlackWhiteStriped() {
    // Black and white vertical bands
    FishSpecies s = baseSpecies();
    setRGB(s.body,   0.05f, 0.05f, 0.06f);
    setRGB(s.belly,  0.92f, 0.92f, 0.92f);
    setRGB(s.fin,    0.05f, 0.05f, 0.06f);
    setRGB(s.accent, 0.95f, 0.95f, 0.95f);
    s.heightScale = 0.95f;
    s.widthScale  = 0.80f;
    s.stripeCount = 4;
    s.stripeHalfWidth = 0.04f;
    s.tailFork    = 0.30f;
    s.dorsalHeight = 0.50f;
    return s;
}

// ---------- Fish body geometry helpers ----------

float profileR(float u) {
    u = clamp01(u);
    float f = std::pow(u, 0.85f);
    float s = std::sin((float)M_PI * f);
    if (s < 0.0f) s = 0.0f;
    return 0.04f + 0.44f * std::pow(s, 0.65f);
}

float lateralOffset(float u, float phase) {
    // Smaller amplitude = a more natural swimming bend.
    return (0.02f + 0.12f * u * u) * std::sin(4.5f * u - phase);
}

V3 bodyPoint(float u, float v, float phase, float heightScale, float widthScale) {
    float R = profileR(u);
    float sv = std::sin(v);
    float cv = std::cos(v);

    float x = 1.5f - 3.0f * u;
    float yScale = 1.15f + 0.15f * sv;
    float y = R * yScale * sv * heightScale;
    float z = R * 0.45f * cv * widthScale + lateralOffset(u, phase);
    return { x, y, z };
}

V3 bodyNormal(float u, float v, float phase, float heightScale, float widthScale) {
    const float e = 0.001f;
    float ua = clamp01(u - e), ub = clamp01(u + e);
    float va = v - e, vb = v + e;

    V3 Pu = v3scale(v3sub(bodyPoint(ub, v, phase, heightScale, widthScale),
                        bodyPoint(ua, v, phase, heightScale, widthScale)), 1.0f / (ub - ua));
    V3 Pv = v3scale(v3sub(bodyPoint(u, vb, phase, heightScale, widthScale),
                        bodyPoint(u, va, phase, heightScale, widthScale)), 1.0f / (vb - va));
    V3 n = v3cross(Pu, Pv);

    V3 P = bodyPoint(u, v, phase, heightScale, widthScale);
    float off = lateralOffset(u, phase);
    V3 outward = { 0.0f, P.y, P.z - off };
    if (v3dot(n, outward) < 0.0f) n = v3scale(n, -1.0f);

    float len = std::sqrt(v3dot(n, n));
    if (len < 1e-6f) return { 0.0f, 1.0f, 0.0f };
    return v3scale(n, 1.0f / len);
}

// Tail outline: length at angle a (a from -1 to 1). The middle is shorter = fork.
static float tailLength(float a, float fork) {
    float edge = 1.0f - std::fabs(a);
    return 1.25f * (1.0f - fork * edge * edge);
}

// ---------- Scale texture ----------

// Grey scale-pattern texture, built once in code. No image file needed.
static GLuint scaleTexture() {
    static GLuint tex = 0;
    if (tex) return tex;

    const int N = 64, CELL = 16;
    static unsigned char img[N * N * 3];

    for (int y = 0; y < N; y++) {
        for (int x = 0; x < N; x++) {
            int row = y / CELL;
            float ox = (row % 2) ? CELL * 0.5f : 0.0f;   // alternate rows are offset
            float lx = std::fmod(x + ox, (float)CELL) / CELL;
            float ly = (y % CELL) / (float)CELL;
            float d = std::sqrt((lx - 0.5f) * (lx - 0.5f) + ly * ly);
            float shade = 0.85f + 0.15f * clamp01((d - 0.35f) / 0.15f);
            unsigned char c = (unsigned char)(shade * 255.0f);
            int i = (y * N + x) * 3;
            img[i] = img[i + 1] = img[i + 2] = c;
        }
    }

    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, N, N, 0, GL_RGB, GL_UNSIGNED_BYTE, img);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    return tex;
}

// ---------- Mouth and gill cover ----------

// Moves a body point slightly outward so the line does not flicker on the body.
static V3 pushOut(V3 p, float u, float phase, float amount) {
    float centre = lateralOffset(u, phase);
    p.z = centre + (p.z - centre) * amount;
    return p;
}

static void drawHeadDetails(float phase, const FishSpecies& st) {
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_LINE_BIT | GL_CURRENT_BIT);
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(1.5f);

    // Mouth: a short dark line at the front of each side of the head.
    glColor4f(0.12f, 0.04f, 0.04f, 0.9f);
    for (int s = 0; s < 2; s++) {
        float v = (s == 0) ? -0.12f : (float)M_PI + 0.12f;
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= 6; i++) {
            float u = 0.004f + 0.07f * i / 6.0f;
            V3 p = bodyPoint(u, v, phase, st.heightScale, st.widthScale);
            p = pushOut(p, u, phase, 1.03f);
            glVertex3f(p.x, p.y, p.z);
        }
        glEnd();
    }

    // Gill cover edge: a curved line behind the eye, bulging toward the tail.
    glColor4f(0.05f, 0.05f, 0.08f, 0.45f);
    for (int s = 0; s < 2; s++) {
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= 12; i++) {
            float t = -1.0f + 2.0f * i / 12.0f;
            float u = 0.19f + 0.03f * (1.0f - t * t);
            float vv = t * 0.8f;
            float v = (s == 0) ? vv : (float)M_PI - vv;
            V3 p = bodyPoint(u, v, phase, st.heightScale, st.widthScale);
            p = pushOut(p, u, phase, 1.03f);
            glVertex3f(p.x, p.y, p.z);
        }
        glEnd();
    }

    glPopAttrib();
}

// ---------- Fish class ----------

Fish::Fish(float startX, float startY, float startZ, float scale, const FishSpecies& species) {
    x = startX; y = startY; z = startZ;
    heading = static_cast<float>(rand() % 360);
    targetHeading = heading;
    speed = 0.85f + (rand() % 10) / 10.0f;
    cruiseY = startY;
    verticalPhase = (rand() % 628) / 100.0f;
    turnTimer = 2.0f + (rand() % 300) / 100.0f;
    avoidTimer = 0.0f;
    sizeScale = scale;
    tailAngle = 0.0f; finAngle = 0.0f; wavePhase = 0.0f;
    style = species;

    // Ensure initial placement never starts inside the tunnel glass or walkway
    const float initMargin = 0.85f * sizeScale + 0.45f;
    if (isInsideTunnelVolume(x, y, z, initMargin)) {
        V3 push;
        if (tunnelRepulsion(x, y, z, initMargin, push)) {
            x += push.x;
            y += push.y;
            z += push.z;
            cruiseY = y;
        }
    }
}

void Fish::update(float dt) {
    wavePhase = globalTime * speed * 6.0f;
    tailAngle = std::sin(wavePhase) * 18.0f;
    finAngle  = std::sin(globalTime * speed * 3.0f) * 20.0f;

    const float minSafeY = std::max(1.2f, sandHeight(x, z) + 0.85f);
    const float maxSafeY = OCEAN_WATER_LEVEL - 1.25f;

    cruiseY = std::max(minSafeY, std::min(cruiseY, maxSafeY));
    y = cruiseY + std::sin(globalTime * speed * 0.7f + verticalPhase) * 0.42f;
    y = std::max(minSafeY, std::min(y, maxSafeY));

    // Oceanarium outer boundaries (64x64)
    const float margin = 4.5f;
    const float limitX = (OCEAN_WIDTH * 0.5f) - margin;
    const float limitZ = (OCEAN_DEPTH * 0.5f) - margin;

    float forceX = 0.0f, forceZ = 0.0f;
    if (x >  limitX) forceX =  limitX - x;
    if (x < -limitX) forceX = -limitX - x;
    if (z >  limitZ) forceZ =  limitZ - z;
    if (z < -limitZ) forceZ = -limitZ - z;

    // Look ahead slightly along current heading for smooth early tunnel steering
    const float radCur = heading * (static_cast<float>(M_PI) / 180.0f);
    const float lookDist = 1.6f + 0.8f * sizeScale;
    const float aheadX = x + std::cos(radCur) * lookDist;
    const float aheadZ = z - std::sin(radCur) * lookDist;

    const float steerMargin = 2.4f + 0.9f * sizeScale;
    V3 tunnelPush = { 0.0f, 0.0f, 0.0f };
    bool nearTunnel = tunnelRepulsion(aheadX, y, aheadZ, steerMargin, tunnelPush);
    if (!nearTunnel) {
        nearTunnel = tunnelRepulsion(x, y, z, steerMargin, tunnelPush);
    }

    if (avoidTimer > 0.0f) {
        avoidTimer = std::max(0.0f, avoidTimer - dt);
    }

    if (forceX != 0.0f || forceZ != 0.0f) {
        // Outer oceanarium wall turnaround
        float escapeHeading = std::atan2(-forceZ, forceX) * (180.0f / static_cast<float>(M_PI));
        targetHeading = escapeHeading;
        turnTimer = 2.0f;
        float diff = targetHeading - heading;
        while (diff >  180.0f) diff -= 360.0f;
        while (diff < -180.0f) diff += 360.0f;
        heading += diff * std::min(3.5f * dt, 1.0f);
    } else if (nearTunnel) {
        // Smooth steering around and/or over the curved glass tunnel
        float pushHoriz = std::sqrt(tunnelPush.x * tunnelPush.x + tunnelPush.z * tunnelPush.z);
        if (pushHoriz > 0.05f) {
            float awayHeading = std::atan2(-tunnelPush.z, tunnelPush.x) * (180.0f / static_cast<float>(M_PI));
            targetHeading = awayHeading;
        }
        // If approaching near the top arch, smoothly raise cruise altitude to glide over it
        if (tunnelPush.y > 0.15f) {
            cruiseY = std::min(maxSafeY, cruiseY + (1.4f + tunnelPush.y) * dt);
        }
        avoidTimer = 1.2f;
        turnTimer  = std::max(turnTimer, 1.6f);

        float diff = targetHeading - heading;
        while (diff >  180.0f) diff -= 360.0f;
        while (diff < -180.0f) diff += 360.0f;
        heading += diff * std::min(3.0f * dt, 1.0f);
    } else {
        turnTimer -= dt;
        if (turnTimer <= 0.0f && avoidTimer <= 0.0f) {
            float delta = static_cast<float>((rand() % 81) - 40);
            // If cruising at low altitude near the tunnel footprint, bias turns outward
            if (y < TUNNEL_CURB_H + TUNNEL_RADIUS + 1.2f &&
                isInsideTunnelFootprint(x, z, 2.5f)) {
                float outDir = (x >= 0.0f) ? 0.0f : 180.0f;
                targetHeading = outDir + static_cast<float>((rand() % 61) - 30);
            } else {
                targetHeading += delta;
            }
            turnTimer = 2.2f + (rand() % 300) / 100.0f;
        }
        float diff = targetHeading - heading;
        while (diff >  180.0f) diff -= 360.0f;
        while (diff < -180.0f) diff += 360.0f;
        heading += diff * std::min(1.5f * dt, 1.0f);
    }

    float radHeading = heading * (static_cast<float>(M_PI) / 180.0f);
    x += std::cos(radHeading) * speed * dt;
    z -= std::sin(radHeading) * speed * dt;

    // Hard safety clamp against oceanarium boundaries
    const float maxX = OCEAN_WIDTH * 0.5f - 1.5f;
    const float maxZ = OCEAN_DEPTH * 0.5f - 1.5f;
    if (x >  maxX) x =  maxX;
    if (x < -maxX) x = -maxX;
    if (z >  maxZ) z =  maxZ;
    if (z < -maxZ) z = -maxZ;

    // Hard exclusion safety: guarantee fish never penetrate the tunnel glass or corridor
    const float hardMargin = 0.85f * sizeScale + 0.45f;
    if (isInsideTunnelVolume(x, y, z, hardMargin)) {
        V3 hardPush;
        if (tunnelRepulsion(x, y, z, hardMargin, hardPush)) {
            x += hardPush.x;
            y += hardPush.y;
            z += hardPush.z;
            y = std::max(minSafeY, std::min(y, maxSafeY));
            if (hardPush.y > 0.05f) {
                cruiseY = std::max(cruiseY, y);
            }
        }
    }
}

// Colour of one body vertex: back-to-belly gradient + stripes + side line.
// u = position along the body (0 head, 1 tail), v = angle around the body.
void Fish::applyVertexColor(float u, float v) const {
    float sv = std::sin(v);   // +1 = back, -1 = belly

    float dorsal = smooth((sv - style.backStart) / 0.5f);

    float c[3];
    for (int k = 0; k < 3; k++) c[k] = lerpf(style.belly[k], style.body[k], dorsal);

    // vertical stripes
    for (int s = 0; s < style.stripeCount; s++) {
        float center = (style.stripeCount == 1)
            ? 0.50f
            : 0.24f + 0.52f * s / (float)(style.stripeCount - 1);
        float m = 1.0f - std::fabs(u - center) / style.stripeHalfWidth;
        if (m > 0.0f) {
            m = smooth(m) * 0.45f;
            for (int k = 0; k < 3; k++) c[k] = lerpf(c[k], style.accent[k], m);
        }
    }

    // thin line along the side
    if (style.lateralLine) {
        float m = smooth(1.0f - std::fabs(sv) / 0.16f);
        float fade = clamp01(u / 0.15f) * clamp01((0.92f - u) / 0.15f);
        m *= fade * 0.9f;
        for (int k = 0; k < 3; k++) c[k] = lerpf(c[k], style.accent[k], m);
    }

    glColor3f(c[0], c[1], c[2]);
}

void Fish::drawBody(float phase) {
    const int slices = 60;
    const int stacks = 26;
    const int uCount = slices + 1;
    const int vCount = stacks + 1;

    // Precompute body positions & normals once per ring vertex (~10x fewer evals)
    static std::vector<V3> pts(uCount * vCount);
    static std::vector<V3> norms(uCount * vCount);
    for (int i = 0; i <= slices; ++i) {
        float u = static_cast<float>(i) / slices;
        for (int j = 0; j <= stacks; ++j) {
            float v = static_cast<float>(j) / stacks * 2.0f * static_cast<float>(M_PI);
            int idx = i * vCount + j;
            pts[idx]   = bodyPoint(u, v, phase, style.heightScale, style.widthScale);
            norms[idx] = bodyNormal(u, v, phase, style.heightScale, style.widthScale);
        }
    }

    // Per-vertex colours drive the material only while the body is drawn.
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    if (USE_SCALE_TEXTURE) {
        glBindTexture(GL_TEXTURE_2D, scaleTexture());
        glEnable(GL_TEXTURE_2D);
    }

    for (int i = 0; i < slices; ++i) {
        float u1 = static_cast<float>(i) / slices;
        float u2 = static_cast<float>(i + 1) / slices;

        glBegin(GL_QUAD_STRIP);
        for (int j = 0; j <= stacks; ++j) {
            float v = static_cast<float>(j) / stacks * 2.0f * static_cast<float>(M_PI);
            float tv = v / (2.0f * static_cast<float>(M_PI)) * 4.0f;

            const int idx1 = i * vCount + j;
            const int idx2 = (i + 1) * vCount + j;

            applyVertexColor(u1, v);
            glNormal3f(norms[idx1].x, norms[idx1].y, norms[idx1].z);
            if (USE_SCALE_TEXTURE) glTexCoord2f(u1 * 6.0f, tv);
            glVertex3f(pts[idx1].x, pts[idx1].y, pts[idx1].z);

            applyVertexColor(u2, v);
            glNormal3f(norms[idx2].x, norms[idx2].y, norms[idx2].z);
            if (USE_SCALE_TEXTURE) glTexCoord2f(u2 * 6.0f, tv);
            glVertex3f(pts[idx2].x, pts[idx2].y, pts[idx2].z);
        }
        glEnd();
    }

    if (USE_SCALE_TEXTURE) glDisable(GL_TEXTURE_2D);
    glDisable(GL_COLOR_MATERIAL);
}

void Fish::drawEyes(float phase) {
    GLfloat eyeIris[]    = { 0.85f, 0.70f, 0.28f, 1.0f };
    GLfloat eyeBlack[]   = { 0.03f, 0.03f, 0.03f, 1.0f };
    GLfloat eyeWhite[]   = { 1.0f, 1.0f, 1.0f, 1.0f };
    GLfloat noSpecular[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glMaterialfv(GL_FRONT, GL_SPECULAR, noSpecular);

    // Eye positions are taken from the body surface.
    V3 eyePos[2] = {
        bodyPoint(0.12f, 0.30f, phase, style.heightScale, style.widthScale),
        bodyPoint(0.12f, (float)M_PI - 0.30f, phase, style.heightScale, style.widthScale)
    };
    float side[2] = { 1.0f, -1.0f };
    float centerLine = lateralOffset(0.12f, phase);

    for (int i = 0; i < 2; i++) {
        // Move the eye slightly into the head so it does not bulge out.
        float eyeZ = centerLine + (eyePos[i].z - centerLine) * 0.85f;

        glPushMatrix();
        glTranslatef(eyePos[i].x, eyePos[i].y, eyeZ);

        // Iris
        glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, eyeIris);
        glutSolidSphere(0.075, 16, 16);

        // Pupil
        glTranslatef(0.015f, 0.0f, 0.04f * side[i]);
        glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, eyeBlack);
        glutSolidSphere(0.05, 16, 16);

        // Tiny highlight
        glTranslatef(0.015f, 0.02f, 0.02f * side[i]);
        glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, eyeWhite);
        glutSolidSphere(0.014, 8, 8);

        glPopMatrix();
    }
}

void Fish::setFinMaterial(float fr, float fg, float fb) {
    GLfloat c[] = { fr, fg, fb, 0.88f };
    GLfloat spec[] = { 0.3f, 0.3f, 0.3f, 1.0f };
    // FRONT_AND_BACK so thin fins keep their colour from both sides
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, c);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
}

// Top fin: rises quickly to a pointed peak, then slopes back.
void Fish::drawDorsalFin(float phase) {
    const int steps = 20;
    const float uStart = 0.18f, uEnd = 0.82f;

    glBegin(GL_TRIANGLE_STRIP);
    glNormal3f(0.0f, 0.0f, 1.0f);
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / steps;
        float u = uStart + (uEnd - uStart) * t;
        V3 base = bodyPoint(u, (float)M_PI * 0.5f, phase, style.heightScale, style.widthScale);

        float shape = (t < 0.30f) ? (t / 0.30f) : std::pow((1.0f - t) / 0.70f, 1.2f);
        float h = style.dorsalHeight * shape;

        glVertex3f(base.x, base.y - 0.02f, base.z);
        glVertex3f(base.x - 0.35f * h, base.y + h, base.z);   // swept back
    }
    glEnd();
}

// Small fin under the rear of the body.
void Fish::drawAnalFin(float phase) {
    const int steps = 10;
    const float uStart = 0.62f, uEnd = 0.82f;

    glBegin(GL_TRIANGLE_STRIP);
    glNormal3f(0.0f, 0.0f, 1.0f);
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / steps;
        float u = uStart + (uEnd - uStart) * t;
        V3 base = bodyPoint(u, (float)M_PI * 1.5f, phase, style.heightScale, style.widthScale);
        float h = 0.32f * std::sin((float)M_PI * t);

        glVertex3f(base.x, base.y + 0.02f, base.z);
        glVertex3f(base.x - 0.15f * t, base.y - h, base.z);
    }
    glEnd();
}

void Fish::drawCurvedFin(float scaleX, float scaleY, float scaleZ) {
    glPushMatrix();
    glScalef(scaleX, scaleY, scaleZ);

    glBegin(GL_TRIANGLE_FAN);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(0.0f, 0.0f, 0.0f);

    for (int i = 0; i <= 10; i++) {
        float t = i / 10.0f;
        float px = -1.2f * t - 0.3f * std::sin(t * (float)M_PI);
        float py = 1.2f * std::sin(t * (float)M_PI * 0.7f);
        glVertex3f(px, py, 0.0f);
    }
    glEnd();

    glPopMatrix();
}

// Two small fins hanging below the front of the body.
void Fish::drawPelvicFins(float phase) {
    V3 belly = bodyPoint(0.27f, (float)M_PI * 1.5f, phase, style.heightScale, style.widthScale);
    float side[2] = { 1.0f, -1.0f };

    for (int i = 0; i < 2; i++) {
        glPushMatrix();
        glTranslatef(belly.x, belly.y + 0.05f, belly.z + 0.18f * style.widthScale * side[i]);
        glRotatef(finAngle * 0.5f * side[i], 1.0f, 0.0f, 0.0f);
        glRotatef(180.0f, 1.0f, 0.0f, 0.0f);   // hang downward
        drawCurvedFin(0.45f, 0.35f, 0.1f);
        glPopMatrix();
    }
}

// Side fins, placed on the body surface.
void Fish::drawPectoralFins(float phase) {
    V3 left  = bodyPoint(0.33f, -0.30f, phase, style.heightScale, style.widthScale);
    V3 right = bodyPoint(0.33f, (float)M_PI + 0.30f, phase, style.heightScale, style.widthScale);

    glPushMatrix();
    glTranslatef(left.x, left.y, left.z);
    glRotatef(finAngle, 1.0f, 0.0f, 0.0f);
    glRotatef(-45.0f, 0.0f, 1.0f, 0.0f);
    drawCurvedFin(0.7f, 0.5f, 0.1f);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(right.x, right.y, right.z);
    glRotatef(-finAngle, 1.0f, 0.0f, 0.0f);
    glRotatef(45.0f, 0.0f, 1.0f, 0.0f);
    drawCurvedFin(0.7f, 0.5f, 0.1f);
    glPopMatrix();
}

// Forked tail with thin dark rays.
void Fish::drawTail() {
    const int n = 16;
    const float spread = 0.6f;   // smaller = shorter tail height
    const float lengthScale = 0.8f;

    glBegin(GL_TRIANGLE_FAN);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(0.0f, 0.0f, 0.0f);
    for (int i = 0; i <= n; i++) {
        float a = -1.0f + 2.0f * i / n;
        float len = lengthScale * tailLength(a, style.tailFork);
        float ang = a * spread;
        glVertex3f(-len * std::cos(ang), len * std::sin(ang), 0.0f);
    }
    glEnd();

    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
    glDisable(GL_LIGHTING);
    glColor3f(0.1f, 0.1f, 0.1f);
    glBegin(GL_LINES);
    for (int i = 1; i < n; i++) {
        float a = -1.0f + 2.0f * i / n;
        float len = lengthScale * tailLength(a, style.tailFork) * 0.92f;
        float ang = a * spread;
        glVertex3f(0.0f, 0.0f, 0.0f);
        glVertex3f(-len * std::cos(ang), len * std::sin(ang), 0.0f);
    }
    glEnd();
    glPopAttrib();
}

void Fish::draw() {
    glPushMatrix();
    glTranslatef(x, y, z);
    glRotatef(heading, 0.0f, 1.0f, 0.0f);
    glScalef(sizeScale, sizeScale, sizeScale);

    GLfloat matSpecular[] = { 0.6f, 0.6f, 0.6f, 1.0f };
    glMaterialfv(GL_FRONT, GL_SPECULAR, matSpecular);
    glMaterialf(GL_FRONT, GL_SHININESS, 50.0f);

    drawBody(wavePhase);
    drawEyes(wavePhase);
    drawHeadDetails(wavePhase, style);

    setFinMaterial(style.fin[0], style.fin[1], style.fin[2]);
    drawDorsalFin(wavePhase);
    drawAnalFin(wavePhase);
    drawPelvicFins(wavePhase);
    drawPectoralFins(wavePhase);

    float dTail = lateralOffset(1.0f, wavePhase);
    glPushMatrix();
    glTranslatef(-1.45f, 0.0f, dTail);
    glRotatef(tailAngle, 0.0f, 1.0f, 0.0f);
    drawTail();
    glPopMatrix();

    glPopMatrix();
}