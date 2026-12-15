#include "particles.h"
#include "common.h"

#include <cmath>
#include <cstdlib>
#include <vector>

namespace {
    struct Particle {
        float x, y, z;
        float speed;
        float phase;
        int   sizeBucket; // 0, 1, or 2 for batched point rendering
        float alpha;
    };

    std::vector<Particle> particles;

    const int   PARTICLE_COUNT = 240;
    const float EDGE_MARGIN    = 1.2f;
    const float BOTTOM_LEVEL   = 0.15f;
    const float BUCKET_SIZES[3] = { 1.6f, 2.3f, 3.0f };

    float randomRange(float minimum, float maximum) {
        float t = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
        return minimum + (maximum - minimum) * t;
    }

    void resetParticle(Particle& p, bool randomHeight) {
        const float halfW = OCEAN_WIDTH * 0.5f - EDGE_MARGIN;
        const float halfD = OCEAN_DEPTH * 0.5f - EDGE_MARGIN;
        const float topY  = OCEAN_WATER_LEVEL - 0.5f;

        // Sample positions strictly outside the walkable tunnel interior
        for (int attempt = 0; attempt < 32; ++attempt) {
            p.x = randomRange(-halfW, halfW);
            p.z = randomRange(-halfD, halfD);
            p.y = randomHeight ? randomRange(BOTTOM_LEVEL, topY) : BOTTOM_LEVEL;
            if (!isInsideTunnelVolume(p.x, p.y, p.z, 0.85f)) break;
        }
        if (isInsideTunnelVolume(p.x, p.y, p.z, 0.85f)) {
            p.x = (p.x >= 0.0f) ? (TUNNEL_RADIUS + 2.0f) : -(TUNNEL_RADIUS + 2.0f);
        }

        // Much slower than rising bubbles
        p.speed = randomRange(0.08f, 0.24f);
        p.phase = randomRange(0.0f, 2.0f * static_cast<float>(M_PI));
        p.sizeBucket = std::rand() % 3;
        p.alpha = randomRange(0.24f, 0.55f);
    }
} // namespace

void initParticles() {
    particles.clear();
    particles.reserve(PARTICLE_COUNT);

    for (int i = 0; i < PARTICLE_COUNT; ++i) {
        Particle p;
        resetParticle(p, true);
        particles.push_back(p);
    }
}

void updateParticles(float dt) {
    const float topY = OCEAN_WATER_LEVEL - 0.45f;
    for (Particle& p : particles) {
        p.y += p.speed * dt;

        // Keep rising particles out of the tunnel interior or recycle at surface
        if (p.y >= topY || isInsideTunnelVolume(p.x, p.y, p.z, 0.45f)) {
            resetParticle(p, false);
        }
    }
}

void drawParticles() {
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT |
                 GL_POINT_BIT | GL_CURRENT_BIT);

    glDisable(GL_LIGHTING);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_POINT_SMOOTH);

    const float dayTint  = mixf(0.45f, 1.0f, dayFactor);
    const float topRange = OCEAN_WATER_LEVEL - 0.45f - BOTTOM_LEVEL;

    // Batch by quantized point size (3 GL_POINTS draw calls instead of 240)
    for (int bucket = 0; bucket < 3; ++bucket) {
        glPointSize(BUCKET_SIZES[bucket]);
        glBegin(GL_POINTS);
        for (const Particle& p : particles) {
            if (p.sizeBucket != bucket) continue;

            float driftX = std::sin(globalTime * 0.45f + p.phase) * 0.20f;
            float driftZ = std::cos(globalTime * 0.35f + p.phase) * 0.20f;
            float px = p.x + driftX;
            float pz = p.z + driftZ;

            if (isInsideTunnelVolume(px, p.y, pz, 0.20f)) continue;

            float normH = clamp01((p.y - BOTTOM_LEVEL) / topRange);
            float edgeFade = clamp01(normH / 0.08f) * clamp01((1.0f - normH) / 0.10f);

            glColor4f(0.75f * dayTint, 0.90f * dayTint, 1.0f * dayTint, p.alpha * edgeFade);
            glVertex3f(px, p.y, pz);
        }
        glEnd();
    }

    glPopAttrib();
}
