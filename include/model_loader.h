#pragma once

#include "common.h"
#include <GL/freeglut.h>
#include <string>
#include <unordered_map>
#include <vector>

struct ModelTransform {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float rotX = 0.0f, rotY = 0.0f, rotZ = 0.0f; // Euler degrees (Y -> X -> Z)
    float scaleX = 1.0f, scaleY = 1.0f, scaleZ = 1.0f;
    float tintR  = 1.0f, tintG  = 1.0f, tintB  = 1.0f;

    void setUniformScale(float s) { scaleX = scaleY = scaleZ = s; }
    void setTint(float r, float g, float b) { tintR = r; tintG = g; tintB = b; }
};

struct ModelMaterial {
    float ambient[4]  = { 0.25f, 0.25f, 0.25f, 1.0f };
    float diffuse[4]  = { 0.85f, 0.85f, 0.85f, 1.0f };
    float specular[4] = { 0.12f, 0.12f, 0.12f, 1.0f };
    float shininess   = 12.0f;
    GLuint diffuseTexId = 0;
    GLuint normalTexId  = 0;
    GLuint armTexId     = 0;
    int    auxMapMode   = 0; // 0=none, 1=packed ARM, 2=roughness-only, 3=AO-only
    bool   doubleSided  = false;
};

struct ModelMesh {
    std::vector<float>        positions;   // 3 floats per vertex
    std::vector<float>        normals;     // 3 floats per vertex
    std::vector<float>        texCoords;   // 2 floats per vertex
    std::vector<float>        colors;      // 4 floats RGBA per vertex (optional)
    std::vector<int>          boneIds;     // 4 ints per vertex (when hasBones)
    std::vector<float>        boneWeights; // 4 floats per vertex (when hasBones)
    std::vector<unsigned int> indices;
    unsigned int              materialIndex   = 0;
    bool                      hasVertexColors = false;
    bool                      hasBones        = false;

    mutable GLuint vboPos          = 0;
    mutable GLuint vboNorm         = 0;
    mutable GLuint vboUV           = 0;
    mutable GLuint vboCol          = 0;
    mutable GLuint ibo             = 0;
    mutable bool   gpuBuffersBuilt = false;
};

struct BoneInfo {
    std::string name;
    float       offsetMat[16]; // row-major 4x4
};

struct AnimNode {
    std::string      name;
    float            localMat[16]; // row-major 4x4 bind-pose local transform
    int              boneIndex   = -1;
    int              parentIndex = -1;
    std::vector<int> children;
};

struct VecKey {
    double time = 0.0;
    float  x = 0.0f, y = 0.0f, z = 0.0f;
};

struct QuatKey {
    double time = 0.0;
    float  w = 1.0f, x = 0.0f, y = 0.0f, z = 0.0f;
};

struct AnimChannel {
    int                  nodeIndex = -1;
    std::vector<VecKey>  posKeys;
    std::vector<QuatKey> rotKeys;
    std::vector<VecKey>  scaleKeys;
};

struct AnimClip {
    std::string                  name;
    double                       durationTicks  = 0.0;
    double                       ticksPerSecond = 24.0;
    std::vector<AnimChannel>     channels;
    std::unordered_map<int, int> nodeToChannel;
};

struct BoneOverride {
    std::string boneName;
    float rotXDeg = 0.0f;
    float rotYDeg = 0.0f;
    float rotZDeg = 0.0f;
    float weight  = 1.0f;
};

struct SkinnedPoseState {
    int   clipA  = -1;
    double timeA = 0.0; // in seconds
    int   clipB  = -1;
    double timeB = 0.0; // in seconds
    float blend  = 0.0f; // 0 = clipA, 1 = clipB
    std::vector<BoneOverride> overrides;
};

struct LoadedModel {
    std::string                path;
    std::vector<ModelMesh>     meshes;
    std::vector<ModelMaterial> materials;
    V3   boundsMin = { 0.0f, 0.0f, 0.0f };
    V3   boundsMax = { 0.0f, 0.0f, 0.0f };
    bool valid     = false;

    // Skeletal animation data (populated when bakeStaticTransforms = false)
    std::vector<BoneInfo>                bones;
    std::unordered_map<std::string, int> boneMap;
    std::vector<AnimNode>                nodes;
    std::unordered_map<std::string, int> nodeMap;
    float                                rootInverseMat[16] = {
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };
    std::vector<AnimClip>                animations;
    bool                                 hasSkeleton = false;
};

// Caches imported 3D models (OBJ/MTL, FBX, glTF/GLB via Assimp) and 2D textures
// (PNG/JPG via stb_image) for fixed-function OpenGL rendering, including CPU LBS skinning.
class ModelManager {
public:
    ~ModelManager();

    // Loads and caches a model from disk. Pass bakeStaticTransforms=false for rigged models.
    const LoadedModel* loadModel(const std::string& path, bool bakeStaticTransforms = true);

    // Loads and caches a standalone 2D texture (PNG/JPG). Returns 0 if unavailable.
    GLuint loadTexture(const std::string& path);

    // Renders a static model using OpenGL 1.1 vertex arrays.
    void drawModel(const LoadedModel* model, const ModelTransform& xform) const;

    // Skeletal animation helpers
    int  findAnimationIndex(const LoadedModel* model, const std::string& nameSubstr) const;
    void evaluatePose(const LoadedModel* model, const SkinnedPoseState& pose,
                      std::vector<float>& outBoneMatrices16,
                      std::vector<float>* outNodeWorldMatrices16 = nullptr) const;
    void drawSkinnedModel(const LoadedModel* model, const ModelTransform& xform,
                          const std::vector<float>& boneMatrices16) const;

    // Releases cached GL textures and CPU mesh buffers.
    void clear(bool glContextValid = true);

private:
    GLuint loadTextureFromFile(const std::string& resolvedPath);
    GLuint createGLTextureRGBA(const unsigned char* pixels, int width, int height);

    std::unordered_map<std::string, LoadedModel> m_models;
    std::unordered_map<std::string, GLuint>      m_textures;
};

ModelManager& getModelManager();
