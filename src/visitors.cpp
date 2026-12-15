#include "visitors.h"

#include <GL/freeglut.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

namespace {

struct VisitorAgent {
    const LoadedModel* model = nullptr;
    ModelTransform     transform;
    SkinnedPoseState   pose;
    std::vector<float> boneMatrices;
    std::vector<float> nodeWorldMatrices;

    int clipIdle = -1;
    int clipWalk = -1;

    // Rig-specific bone names for procedural head-look and arm gestures
    std::string neckBone;
    std::string headBone;
    std::string upperArmRBone;
    std::string lowerArmRBone;
    std::string handRBone;
    std::string upperArmLBone;
    std::string lowerArmLBone;
    int         handNodeIndex = -1;

    VisitorBehavior behavior       = VISITOR_WALKING;
    VisitorBehavior activeAction   = VISITOR_OBSERVING; // gesture when paused
    bool            isStroller     = false;             // patrols along Z or stays at railing
    float           sideSign       = 1.0f;              // -1 = left reef, +1 = right reef

    float baseScale    = 1.0f;
    float groundOffset = 0.0f;
    float radius       = 0.45f;

    float targetYaw    = 0.0f;
    float walkSpeed    = 1.05f;
    float walkMinZ     = -17.0f;
    float walkMaxZ     =  17.0f;
    float laneX        = -1.9f;
    float walkDirZ     = -1.0f;
    float stateTimer   = 5.0f;

    float animBlend    = 0.0f; // 0 = clipA (idle), 1 = clipB (walk)
    float gestureBlend = 0.0f; // 0..1 smooth blend for point/photo pose
    float headYawDeg   = 0.0f;
    float headPitchDeg = 0.0f;
    float photoPulse   = 0.0f;
};

std::vector<VisitorAgent> g_visitors;

float clampVal(float v, float lo, float hi) {
    return std::max(lo, std::min(v, hi));
}

float mixAngle(float a, float b, float t) {
    float d = b - a;
    while (d >  180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return a + d * t;
}

void logModelDiagnostics(const LoadedModel* m) {
    if (!m || !m->valid) return;
    std::cout << "[Visitors] Loaded rig '" << m->path << "': "
              << "meshes=" << m->meshes.size()
              << ", nodes=" << m->nodes.size()
              << ", bones=" << m->bones.size()
              << ", anims=" << m->animations.size() << "\n";
}

void calibrateHumanHeight(VisitorAgent& v, float targetHeightMeters) {
    if (!v.model || !v.model->valid) return;
    v.pose.clipA = (v.clipIdle >= 0) ? v.clipIdle : 0;
    v.pose.clipB = -1;
    v.pose.blend = 0.0f;
    v.pose.timeA = 0.0;
    getModelManager().evaluatePose(v.model, v.pose, v.boneMatrices, &v.nodeWorldMatrices);

    float minY =  1e9f;
    float maxY = -1e9f;
    for (const ModelMesh& mesh : v.model->meshes) {
        size_t vc = mesh.positions.size() / 3;
        for (size_t i = 0; i < vc; ++i) {
            float px = mesh.positions[i * 3 + 0];
            float py = mesh.positions[i * 3 + 1];
            float pz = mesh.positions[i * 3 + 2];
            float outY = py;
            if (mesh.hasBones) {
                float sy = 0.0f;
                bool any = false;
                for (int s = 0; s < 4; ++s) {
                    int bId = mesh.boneIds[i * 4 + s];
                    float w = mesh.boneWeights[i * 4 + s];
                    if (bId < 0 || w <= 0.0f) continue;
                    any = true;
                    const float* m = &v.boneMatrices[static_cast<size_t>(bId) * 16];
                    sy += w * (m[4] * px + m[5] * py + m[6] * pz + m[7]);
                }
                if (any) outY = sy;
            }
            minY = std::min(minY, outY);
            maxY = std::max(maxY, outY);
        }
    }

    float rawH = maxY - minY;
    if (rawH > 1e-4f) {
        v.baseScale = targetHeightMeters / rawH;
        v.groundOffset = -minY * v.baseScale;
    } else {
        v.baseScale = 1.0f;
        v.groundOffset = 0.0f;
    }
    v.transform.setUniformScale(v.baseScale);
    v.transform.y = v.groundOffset;

    auto nIt = v.model->nodeMap.find(v.handRBone);
    v.handNodeIndex = (nIt != v.model->nodeMap.end()) ? nIt->second : -1;
}

// Finds nearest fish outside the glass relative to visitor position to drive head-look.
void computeFishLookTarget(const VisitorAgent& v, const std::vector<Fish>& fishSchool,
                           float& outWorldYawDeg, float& outLocalHeadYaw, float& outLocalHeadPitch) {
    float bestDistSq = 1e9f;
    float bestDx = v.sideSign * 8.0f;
    float bestDy = 1.2f;
    float bestDz = 0.0f;

    const float eyeY = 1.50f;
    for (const Fish& f : fishSchool) {
        float dx = f.x - v.transform.x;
        float dy = f.y - eyeY;
        float dz = f.z - v.transform.z;
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            bestDx = dx; bestDy = dy; bestDz = dz;
        }
    }

    outWorldYawDeg = std::atan2(bestDx, bestDz) * (180.0f / static_cast<float>(M_PI));
    float relYaw = outWorldYawDeg - v.transform.rotY;
    while (relYaw >  180.0f) relYaw -= 360.0f;
    while (relYaw < -180.0f) relYaw += 360.0f;

    float horiz = std::sqrt(bestDx * bestDx + bestDz * bestDz);
    float pitch = std::atan2(bestDy, std::max(horiz, 0.5f)) * (180.0f / static_cast<float>(M_PI));

    outLocalHeadYaw   = clampVal(relYaw, -42.0f, 42.0f);
    outLocalHeadPitch = clampVal(pitch, -18.0f, 38.0f);
}

void applyProceduralOverrides(VisitorAgent& v) {
    v.pose.overrides.clear();
    const float g = v.gestureBlend;

    // Subtle head tracking toward fish whenever observing, pointing, or taking a photo
    float lookWeight = (v.behavior == VISITOR_WALKING) ? 0.25f : 1.0f;
    if (!v.neckBone.empty()) {
        v.pose.overrides.push_back({ v.neckBone, -v.headPitchDeg * 0.35f, v.headYawDeg * 0.35f, 0.0f, lookWeight });
    }
    if (!v.headBone.empty()) {
        v.pose.overrides.push_back({ v.headBone, -v.headPitchDeg * 0.65f, v.headYawDeg * 0.65f, 0.0f, lookWeight });
    }

    if (g <= 0.01f) return;

    if (v.behavior == VISITOR_POINTING) {
        // Raise right arm forward & slightly upward to point toward fish outside glass
        if (!v.upperArmRBone.empty()) {
            v.pose.overrides.push_back({ v.upperArmRBone, -72.0f, -12.0f, -18.0f, g });
        }
        if (!v.lowerArmRBone.empty()) {
            v.pose.overrides.push_back({ v.lowerArmRBone, -12.0f, 0.0f, 0.0f, g });
        }
    } else if (v.behavior == VISITOR_PHOTO) {
        // Raise both arms in front of chest/eyes holding smartphone toward glass
        if (!v.upperArmRBone.empty()) {
            v.pose.overrides.push_back({ v.upperArmRBone, -58.0f, 18.0f, -16.0f, g });
        }
        if (!v.lowerArmRBone.empty()) {
            v.pose.overrides.push_back({ v.lowerArmRBone, -62.0f, 0.0f, 14.0f, g });
        }
        if (!v.upperArmLBone.empty()) {
            v.pose.overrides.push_back({ v.upperArmLBone, -54.0f, -18.0f, 16.0f, g });
        }
        if (!v.lowerArmLBone.empty()) {
            v.pose.overrides.push_back({ v.lowerArmLBone, -62.0f, 0.0f, -14.0f, g });
        }
    }
}

void drawContactShadow(float x, float z, float radius) {
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    glBegin(GL_TRIANGLE_FAN);
    glColor4f(0.02f, 0.04f, 0.07f, 0.34f);
    glVertex3f(x, 0.009f, z);
    glColor4f(0.02f, 0.04f, 0.07f, 0.0f);
    const int segs = 18;
    for (int i = 0; i <= segs; ++i) {
        float a = i * (2.0f * static_cast<float>(M_PI) / segs);
        glVertex3f(x + std::cos(a) * radius, 0.009f, z + std::sin(a) * radius);
    }
    glEnd();

    glPopAttrib();
}

void drawSmartphoneInHand(const VisitorAgent& v) {
    if (v.behavior != VISITOR_PHOTO || v.gestureBlend < 0.45f) return;
    if (v.handNodeIndex < 0) return;
    if (v.nodeWorldMatrices.size() < static_cast<size_t>(v.handNodeIndex + 1) * 16) return;

    // Extract hand position in model-space (rootInverse * nodeWorld) and normalize basis
    // axes so any armature 100x scale baked into the node hierarchy never scales the phone!
    const float* nw = &v.nodeWorldMatrices[static_cast<size_t>(v.handNodeIndex) * 16];
    const float* ri = v.model->rootInverseMat;
    float rm[16];
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            rm[r * 4 + c] =
                ri[r * 4 + 0] * nw[0 * 4 + c] +
                ri[r * 4 + 1] * nw[1 * 4 + c] +
                ri[r * 4 + 2] * nw[2 * 4 + c] +
                ri[r * 4 + 3] * nw[3 * 4 + c];
        }
    }

    // World-space hand position = transform * (rm * origin)
    float hx = rm[3], hy = rm[7], hz = rm[11];
    float radY = v.transform.rotY * static_cast<float>(M_PI) / 180.0f;
    float cy = std::cos(radY), sy = std::sin(radY);
    float sx = hx * v.transform.scaleX;
    float syPos = hy * v.transform.scaleY;
    float sz = hz * v.transform.scaleZ;
    float wx = v.transform.x + ( sx * cy + sz * sy);
    float wy = v.transform.y + syPos;
    float wz = v.transform.z + (-sx * sy + sz * cy);

    glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_CURRENT_BIT);
    glPushMatrix();
    glTranslatef(wx, wy + 0.05f, wz);
    glRotatef(v.transform.rotY, 0.0f, 1.0f, 0.0f);
    glTranslatef(0.0f, 0.02f, 0.08f);

    // Sleek dark phone body (~8.5cm x 15cm x 1.4cm in world meters)
    GLfloat bodyMat[4] = { 0.08f, 0.09f, 0.12f, 1.0f };
    GLfloat noEmit[4]  = { 0.0f, 0.0f, 0.0f, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, bodyMat);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, noEmit);
    glPushMatrix();
    glScalef(0.085f, 0.150f, 0.014f);
    glutSolidCube(1.0);
    glPopMatrix();

    // Glowing smartphone screen facing the visitor
    float flash = (std::sin(v.photoPulse * 2.2f) > 0.92f) ? 0.95f : 0.50f;
    GLfloat scrEmit[4] = { 0.20f * flash, 0.65f * flash, 0.95f * flash, 1.0f };
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, scrEmit);
    glPushMatrix();
    glTranslatef(0.0f, 0.0f, -0.008f);
    glScalef(0.072f, 0.130f, 0.004f);
    glutSolidCube(1.0);
    glPopMatrix();

    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, noEmit);
    glPopMatrix();
    glPopAttrib();
}

VisitorAgent makeVisitor(const std::string& path,
                         float targetHeight,
                         float x, float z,
                         float rotY,
                         bool isStroller,
                         VisitorBehavior initialBehavior,
                         VisitorBehavior pauseAction,
                         float sideSign,
                         const std::string& idleName,
                         const std::string& walkName,
                         const std::string& upperR,
                         const std::string& lowerR,
                         const std::string& handR,
                         const std::string& upperL,
                         const std::string& lowerL,
                         float walkMinZ = -17.0f,
                         float walkMaxZ =  17.0f,
                         float tintR = 1.0f, float tintG = 1.0f, float tintB = 1.0f) {
    ModelManager& mm = getModelManager();
    VisitorAgent v;
    v.model = mm.loadModel(path, false);
    if (!v.model || !v.model->valid || !v.model->hasSkeleton) {
        std::cerr << "[Visitors] Warning: failed to load rigged visitor '" << path << "'\n";
        return v;
    }
    logModelDiagnostics(v.model);

    v.clipIdle = mm.findAnimationIndex(v.model, idleName);
    v.clipWalk = mm.findAnimationIndex(v.model, walkName);
    v.neckBone = "Neck";
    v.headBone = "Head";
    v.upperArmRBone = upperR;
    v.lowerArmRBone = lowerR;
    v.handRBone     = handR;
    v.upperArmLBone = upperL;
    v.lowerArmLBone = lowerL;

    calibrateHumanHeight(v, targetHeight);
    v.transform.setTint(tintR, tintG, tintB);

    v.laneX = clampVal(x, -3.05f, 3.05f);
    v.transform.x = v.laneX;
    v.transform.z = clampVal(z, -20.0f, 20.0f);
    v.transform.rotY = rotY;
    v.targetYaw = rotY;
    v.isStroller = isStroller;
    v.behavior = initialBehavior;
    v.activeAction = pauseAction;
    v.sideSign = sideSign;
    v.walkMinZ = walkMinZ;
    v.walkMaxZ = walkMaxZ;
    v.walkDirZ = (rotY > 90.0f || rotY < -90.0f) ? -1.0f : 1.0f;
    v.animBlend = (initialBehavior == VISITOR_WALKING) ? 1.0f : 0.0f;
    v.gestureBlend = (initialBehavior == VISITOR_POINTING || initialBehavior == VISITOR_PHOTO) ? 1.0f : 0.0f;

    v.pose.clipA = (v.clipIdle >= 0) ? v.clipIdle : 0;
    v.pose.clipB = (v.clipWalk >= 0) ? v.clipWalk : v.pose.clipA;
    v.pose.blend = v.animBlend;
    return v;
}

} // namespace

void initVisitors() {
    g_visitors.clear();

    // 1. Casual Man: slow walker along left side lane, pauses to observe fish
    VisitorAgent v1 = makeVisitor(
        "assets/models/visitors/man_casual.glb", 1.78f,
        -1.95f, 10.5f, 180.0f, true, VISITOR_WALKING, VISITOR_OBSERVING, -1.0f,
        "Man_Idle", "Man_Walk",
        "UpperArm.R", "LowerArm.R", "Palm.R", "UpperArm.L", "LowerArm.L",
        -15.0f, 14.0f
    );
    v1.walkSpeed = 0.95f;
    v1.stateTimer = 8.5f;
    if (v1.model && v1.model->valid) g_visitors.push_back(std::move(v1));

    // 2. Casual Woman: slow walker along right side lane, stops to take smartphone photos
    VisitorAgent v2 = makeVisitor(
        "assets/models/visitors/woman_casual.glb", 1.66f,
        2.05f, 6.5f, 90.0f, true, VISITOR_PHOTO, VISITOR_PHOTO, 1.0f,
        "Female_Idle", "Female_Walk",
        "UpperArm.R", "LowerArm.R", "Palm.R", "UpperArm.L", "LowerArm.L",
        -14.0f, 15.0f
    );
    v2.walkSpeed = 0.90f;
    v2.stateTimer = 7.5f;
    if (v2.model && v2.model->valid) g_visitors.push_back(std::move(v2));

    // 3. Hoodie Visitor: standing near right railing, alternates observing & pointing at fish
    VisitorAgent v3 = makeVisitor(
        "assets/models/visitors/hoodie_character.glb", 1.74f,
        2.55f, -3.5f, 80.0f, false, VISITOR_POINTING, VISITOR_POINTING, 1.0f,
        "Idle_Neutral", "Walk",
        "UpperArm.R", "LowerArm.R", "Wrist.R", "UpperArm.L", "LowerArm.L"
    );
    v3.stateTimer = 7.0f;
    if (v3.model && v3.model->valid) g_visitors.push_back(std::move(v3));

    // 4. Woman in Dress: standing near left railing observing coral reef & taking photos
    VisitorAgent v4 = makeVisitor(
        "assets/models/visitors/woman_dress.glb", 1.64f,
        -2.55f, -1.5f, -85.0f, false, VISITOR_OBSERVING, VISITOR_PHOTO, -1.0f,
        "Female_Idle", "Female_Walk",
        "UpperArm.R", "LowerArm.R", "Palm.R", "UpperArm.L", "LowerArm.L"
    );
    v4.stateTimer = 8.0f;
    if (v4.model && v4.model->valid) g_visitors.push_back(std::move(v4));

    // 5. Casual-Tinted Visitor: strolling along deeper left lane
    VisitorAgent v5 = makeVisitor(
        "assets/models/visitors/animated_human.glb", 1.72f,
        -1.75f, -11.5f, 0.0f, true, VISITOR_WALKING, VISITOR_OBSERVING, -1.0f,
        "Idle", "Walk",
        "RightArm", "RightForeArm", "RightHand", "LeftArm", "LeftForeArm",
        -18.0f, -4.0f, 0.34f, 0.42f, 0.54f
    );
    v5.walkSpeed = 0.85f;
    v5.stateTimer = 9.0f;
    if (v5.model && v5.model->valid) g_visitors.push_back(std::move(v5));

    std::cout << "[Visitors] Initialized " << g_visitors.size()
              << " animated human visitors inside tunnel.\n";
}

void updateVisitors(float dt, const std::vector<Fish>& fishSchool, float camX, float camZ) {
    ModelManager& mm = getModelManager();

    for (size_t i = 0; i < g_visitors.size(); ++i) {
        VisitorAgent& v = g_visitors[i];
        if (!v.model || !v.model->valid) continue;

        v.pose.timeA += dt;
        v.pose.timeB += dt;
        v.photoPulse += dt;

        // Compute gaze target toward nearest fish
        float fishYaw = v.transform.rotY, headY = 0.0f, headP = 0.0f;
        computeFishLookTarget(v, fishSchool, fishYaw, headY, headP);

        v.stateTimer -= dt;
        if (v.stateTimer <= 0.0f) {
            if (v.isStroller) {
                if (v.behavior == VISITOR_WALKING) {
                    v.behavior = v.activeAction;
                    v.stateTimer = 4.5f;
                } else {
                    v.behavior = VISITOR_WALKING;
                    v.targetYaw = (v.walkDirZ > 0.0f) ? 0.0f : 180.0f;
                    v.stateTimer = 6.5f;
                }
            } else {
                v.behavior = (v.behavior == VISITOR_OBSERVING) ? v.activeAction : VISITOR_OBSERVING;
                v.stateTimer = 4.2f;
            }
        }

        // Smooth animation cross-fading (Idle <-> Walk) & gesture fade
        float targetAnimBlend = (v.behavior == VISITOR_WALKING) ? 1.0f : 0.0f;
        v.animBlend = mixf(v.animBlend, targetAnimBlend, std::min(3.5f * dt, 1.0f));
        v.pose.blend = v.animBlend;

        float targetGest = (v.behavior == VISITOR_POINTING || v.behavior == VISITOR_PHOTO) ? 1.0f : 0.0f;
        v.gestureBlend = mixf(v.gestureBlend, targetGest, std::min(3.0f * dt, 1.0f));

        if (v.behavior == VISITOR_WALKING) {
            // Yield gently if another visitor or camera is directly ahead
            bool blocked = false;
            float nextZ = v.transform.z + v.walkDirZ * v.walkSpeed * dt;

            for (size_t j = 0; j < g_visitors.size(); ++j) {
                if (i == j) continue;
                float dx = v.transform.x - g_visitors[j].transform.x;
                float dz = nextZ - g_visitors[j].transform.z;
                if (dx * dx + dz * dz < 1.15f * 1.15f) {
                    blocked = true;
                    break;
                }
            }
            float camDx = v.transform.x - camX;
            float camDz = nextZ - camZ;
            if (camDx * camDx + camDz * camDz < 1.05f * 1.05f) {
                blocked = true;
            }

            if (!blocked) {
                v.transform.z = nextZ;
            }
            if (v.transform.z <= v.walkMinZ) { v.walkDirZ =  1.0f; v.targetYaw =   0.0f; }
            if (v.transform.z >= v.walkMaxZ) { v.walkDirZ = -1.0f; v.targetYaw = 180.0f; }
            v.headYawDeg   = mixf(v.headYawDeg,   headY * 0.45f, std::min(3.0f * dt, 1.0f));
            v.headPitchDeg = mixf(v.headPitchDeg, headP * 0.45f, std::min(3.0f * dt, 1.0f));
        } else {
            // Turn body gently toward the observed fish outside the tunnel glass
            v.targetYaw = fishYaw;
            v.headYawDeg   = mixf(v.headYawDeg,   headY, std::min(3.5f * dt, 1.0f));
            v.headPitchDeg = mixf(v.headPitchDeg, headP, std::min(3.5f * dt, 1.0f));
        }

        // Strict walkway & railing boundaries (|x| <= 3.1, z inside tunnel)
        v.transform.x = clampVal(v.transform.x, -3.05f, 3.05f);
        v.transform.z = clampVal(v.transform.z, -20.5f, 20.5f);
        v.transform.y = v.groundOffset;
        v.transform.rotY = mixAngle(v.transform.rotY, v.targetYaw, std::min(3.5f * dt, 1.0f));

        applyProceduralOverrides(v);
        mm.evaluatePose(v.model, v.pose, v.boneMatrices, &v.nodeWorldMatrices);
    }
}

void resolveCameraVisitorCollision(float& camX, float& camZ) {
    for (const VisitorAgent& v : g_visitors) {
        float dx = camX - v.transform.x;
        float dz = camZ - v.transform.z;
        float minDist = v.radius + 0.45f;
        float d2 = dx * dx + dz * dz;
        if (d2 < minDist * minDist) {
            float d = std::sqrt(d2);
            if (d < 1e-4f) {
                camX += minDist;
            } else {
                camX = v.transform.x + (dx / d) * minDist;
                camZ = v.transform.z + (dz / d) * minDist;
            }
        }
    }
}

void drawVisitors() {
    ModelManager& mm = getModelManager();
    for (const VisitorAgent& v : g_visitors) {
        if (!v.model || !v.model->valid) continue;
        drawContactShadow(v.transform.x, v.transform.z, v.radius * 0.92f);
        mm.drawSkinnedModel(v.model, v.transform, v.boneMatrices);
        drawSmartphoneInHand(v);
    }
}
