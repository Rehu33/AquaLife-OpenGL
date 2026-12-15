#include "common.h"

const float TANK_WIDTH  = 20.0f;
const float TANK_HEIGHT = 10.0f;
const float TANK_DEPTH  = 15.0f;
const float WATER_LEVEL = TANK_HEIGHT - 0.35f;

const float OCEAN_WIDTH       = 64.0f;
const float OCEAN_DEPTH       = 64.0f;
const float OCEAN_HEIGHT      = 16.5f;
const float OCEAN_WATER_LEVEL = 16.0f;

const float TUNNEL_RADIUS     = 4.2f;
const float TUNNEL_CURB_H     = 0.65f;
const float TUNNEL_LENGTH     = 44.0f;
const float TUNNEL_HALF_LEN   = TUNNEL_LENGTH * 0.5f;
const float TUNNEL_WALK_MAX_X = 3.25f;
const float TUNNEL_EYE_HEIGHT = 1.65f;

float globalTime = 0.0f;
bool isPaused = false;
bool isNight = false;
float dayFactor = 1.0f;

std::vector<Bubble> bubbles;
std::vector<Plant> plants;

bool isInsideTunnelFootprint(float x, float z, float margin) {
    const float halfW = TUNNEL_RADIUS + 0.45f + margin;
    const float halfL = TUNNEL_HALF_LEN + 2.5f + margin;
    return std::fabs(x) <= halfW && std::fabs(z) <= halfL;
}

bool isInsideTunnelVolume(float x, float y, float z, float margin) {
    const float halfL = TUNNEL_HALF_LEN + 2.5f + margin;
    if (std::fabs(z) > halfL) return false;

    const float r = TUNNEL_RADIUS + 0.25f + margin;
    if (y < -1.5f - margin) return false;
    if (y <= TUNNEL_CURB_H) {
        return std::fabs(x) <= (r + 0.2f);
    }

    const float dy = y - TUNNEL_CURB_H;
    return (x * x + dy * dy) <= (r * r);
}

bool tunnelRepulsion(float x, float y, float z, float margin, V3& outPush) {
    outPush = { 0.0f, 0.0f, 0.0f };
    const float halfL = TUNNEL_HALF_LEN + 2.5f + margin;
    if (std::fabs(z) > halfL) return false;
    if (y < -1.5f - margin) return false;

    const float r = TUNNEL_RADIUS + 0.25f + margin;
    const float zPen = halfL - std::fabs(z);
    const float signZ = (z >= 0.0f) ? 1.0f : -1.0f;

    // Below curb height: compare horizontal curb push vs portal Z-cap push
    if (y <= TUNNEL_CURB_H) {
        const float curbHalfW = r + 0.2f;
        if (std::fabs(x) < curbHalfW) {
            float xPen = curbHalfW - std::fabs(x);
            if (zPen < xPen) {
                outPush.z = signZ * zPen;
            } else {
                float signX = (x >= 0.0f) ? 1.0f : -1.0f;
                outPush.x = signX * xPen;
            }
            return true;
        }
        return false;
    }

    // Semicircular glass arch: compare radial arch push vs portal Z-cap push
    const float dy = y - TUNNEL_CURB_H;
    float distSq = x * x + dy * dy;
    if (distSq < r * r) {
        float dist = std::sqrt(distSq);
        float radPen = r - dist;
        if (zPen < radPen) {
            outPush.z = signZ * zPen;
        } else if (dist < 1e-4f) {
            outPush.y = radPen;
        } else {
            outPush.x = (x / dist) * radPen;
            outPush.y = (dy / dist) * radPen;
        }
        return true;
    }
    return false;
}