#include "shader_pipeline.h"
#include "model_loader.h"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

namespace {

// ---------- Row-major 4x4 matrix helpers (matching aiMatrix4x4) ----------

void copyAiMat(const aiMatrix4x4& src, float dst[16]) {
    dst[0]  = src.a1; dst[1]  = src.a2; dst[2]  = src.a3; dst[3]  = src.a4;
    dst[4]  = src.b1; dst[5]  = src.b2; dst[6]  = src.b3; dst[7]  = src.b4;
    dst[8]  = src.c1; dst[9]  = src.c2; dst[10] = src.c3; dst[11] = src.c4;
    dst[12] = src.d1; dst[13] = src.d2; dst[14] = src.d3; dst[15] = src.d4;
}

void matIdentity(float m[16]) {
    std::memset(m, 0, sizeof(float) * 16);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

void matMul(const float a[16], const float b[16], float out[16]) {
    float r[16];
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            r[row * 4 + col] =
                a[row * 4 + 0] * b[0 * 4 + col] +
                a[row * 4 + 1] * b[1 * 4 + col] +
                a[row * 4 + 2] * b[2 * 4 + col] +
                a[row * 4 + 3] * b[3 * 4 + col];
        }
    }
    std::memcpy(out, r, sizeof(float) * 16);
}

void matFromEulerDeg(float rxDeg, float ryDeg, float rzDeg, float out[16]) {
    aiMatrix4x4 mx, my, mz;
    aiMatrix4x4::RotationX(rxDeg * static_cast<float>(M_PI) / 180.0f, mx);
    aiMatrix4x4::RotationY(ryDeg * static_cast<float>(M_PI) / 180.0f, my);
    aiMatrix4x4::RotationZ(rzDeg * static_cast<float>(M_PI) / 180.0f, mz);
    aiMatrix4x4 combined = my * mx * mz;
    copyAiMat(combined, out);
}

void matFromTRS(const aiVector3D& pos, const aiQuaternion& rot, const aiVector3D& scl, float out[16]) {
    aiMatrix4x4 m(scl, rot, pos);
    copyAiMat(m, out);
}

void decomposeTRS(const float m[16], aiVector3D& pos, aiQuaternion& rot, aiVector3D& scl) {
    aiMatrix4x4 am(
        m[0],  m[1],  m[2],  m[3],
        m[4],  m[5],  m[6],  m[7],
        m[8],  m[9],  m[10], m[11],
        m[12], m[13], m[14], m[15]
    );
    am.Decompose(scl, rot, pos);
}

aiVector3D interpVec(const std::vector<VecKey>& keys, double ticks) {
    if (keys.empty()) return aiVector3D(0.0f, 0.0f, 0.0f);
    if (keys.size() == 1 || ticks <= keys.front().time) {
        return aiVector3D(keys.front().x, keys.front().y, keys.front().z);
    }
    if (ticks >= keys.back().time) {
        return aiVector3D(keys.back().x, keys.back().y, keys.back().z);
    }

    auto it = std::upper_bound(keys.begin(), keys.end(), ticks,
        [](double t, const VecKey& k) { return t < k.time; });
    size_t idx1 = static_cast<size_t>(it - keys.begin());
    size_t idx0 = idx1 - 1;

    double span = keys[idx1].time - keys[idx0].time;
    float factor = (span > 1e-6) ? static_cast<float>((ticks - keys[idx0].time) / span) : 0.0f;
    return aiVector3D(
        keys[idx0].x + (keys[idx1].x - keys[idx0].x) * factor,
        keys[idx0].y + (keys[idx1].y - keys[idx0].y) * factor,
        keys[idx0].z + (keys[idx1].z - keys[idx0].z) * factor
    );
}

aiQuaternion interpQuat(const std::vector<QuatKey>& keys, double ticks) {
    if (keys.empty()) return aiQuaternion(1.0f, 0.0f, 0.0f, 0.0f);
    if (keys.size() == 1 || ticks <= keys.front().time) {
        return aiQuaternion(keys.front().w, keys.front().x, keys.front().y, keys.front().z);
    }
    if (ticks >= keys.back().time) {
        return aiQuaternion(keys.back().w, keys.back().x, keys.back().y, keys.back().z);
    }

    auto it = std::upper_bound(keys.begin(), keys.end(), ticks,
        [](double t, const QuatKey& k) { return t < k.time; });
    size_t idx1 = static_cast<size_t>(it - keys.begin());
    size_t idx0 = idx1 - 1;

    double span = keys[idx1].time - keys[idx0].time;
    float factor = (span > 1e-6) ? static_cast<float>((ticks - keys[idx0].time) / span) : 0.0f;

    aiQuaternion q0(keys[idx0].w, keys[idx0].x, keys[idx0].y, keys[idx0].z);
    aiQuaternion q1(keys[idx1].w, keys[idx1].x, keys[idx1].y, keys[idx1].z);
    aiQuaternion out;
    aiQuaternion::Interpolate(out, q0, q1, factor);
    out.Normalize();
    return out;
}

std::string toLowerCopy(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

int buildNodeTree(const aiNode* aiN, int parentIdx, LoadedModel& model) {
    int myIdx = static_cast<int>(model.nodes.size());
    model.nodes.emplace_back();

    model.nodes[myIdx].name = aiN->mName.C_Str();
    copyAiMat(aiN->mTransformation, model.nodes[myIdx].localMat);
    model.nodes[myIdx].parentIndex = parentIdx;
    auto boneIt = model.boneMap.find(model.nodes[myIdx].name);
    model.nodes[myIdx].boneIndex = (boneIt != model.boneMap.end()) ? boneIt->second : -1;

    if (!model.nodes[myIdx].name.empty()) {
        model.nodeMap[model.nodes[myIdx].name] = myIdx;
    }

    for (unsigned int c = 0; c < aiN->mNumChildren; ++c) {
        int childIdx = buildNodeTree(aiN->mChildren[c], myIdx, model);
        model.nodes[myIdx].children.push_back(childIdx);
    }
    return myIdx;
}

std::string resolveExistingPath(const std::string& rawPath) {
    if (fs::exists(rawPath)) return fs::weakly_canonical(rawPath).string();
    std::string parentTry = "../" + rawPath;
    if (fs::exists(parentTry)) return fs::weakly_canonical(parentTry).string();
    return rawPath;
}

std::string resolveTexturePath(const fs::path& modelDir, const char* aiTexPath) {
    if (!aiTexPath || aiTexPath[0] == '\0') return "";
    fs::path p(aiTexPath);
    if (p.is_absolute() && fs::exists(p)) return fs::weakly_canonical(p).string();

    fs::path candidate = modelDir / p;
    if (fs::exists(candidate)) return fs::weakly_canonical(candidate).string();

    fs::path texFolder = modelDir / "textures" / p.filename();
    if (fs::exists(texFolder)) return fs::weakly_canonical(texFolder).string();

    fs::path sameFolder = modelDir / p.filename();
    if (fs::exists(sameFolder)) return fs::weakly_canonical(sameFolder).string();

    return "";
}

bool getMaterialTexturePath(const aiMaterial* mat, aiString& outPath) {
    if (mat->GetTextureCount(aiTextureType_DIFFUSE) > 0 &&
        mat->GetTexture(aiTextureType_DIFFUSE, 0, &outPath) == AI_SUCCESS) {
        return true;
    }
    if (mat->GetTextureCount(aiTextureType_BASE_COLOR) > 0 &&
        mat->GetTexture(aiTextureType_BASE_COLOR, 0, &outPath) == AI_SUCCESS) {
        return true;
    }
    return false;
}

bool getFirstTextureOfTypes(const aiMaterial* mat, const aiTextureType* types, size_t count, aiString& outPath) {
    for (size_t i = 0; i < count; ++i) {
        if (mat->GetTextureCount(types[i]) > 0 &&
            mat->GetTexture(types[i], 0, &outPath) == AI_SUCCESS) {
            return true;
        }
    }
    return false;
}

std::string findSiblingMapPath(const std::string& resolvedDiffuse, const char* targetTag) {
    if (resolvedDiffuse.empty()) return "";
    auto checkExtensions = [](const fs::path& baseCand) -> std::string {
        if (fs::exists(baseCand)) return baseCand.string();
        fs::path asJpg = baseCand;
        asJpg.replace_extension(".jpg");
        if (fs::exists(asJpg)) return asJpg.string();
        fs::path asPng = baseCand;
        asPng.replace_extension(".png");
        if (fs::exists(asPng)) return asPng.string();
        return "";
    };
    size_t pos = resolvedDiffuse.rfind("_diff_");
    if (pos != std::string::npos) {
        std::string hit = checkExtensions(fs::path(resolvedDiffuse.substr(0, pos) + targetTag + resolvedDiffuse.substr(pos + 5)));
        if (!hit.empty()) return hit;
    }
    pos = resolvedDiffuse.rfind("_diff.");
    if (pos != std::string::npos) {
        std::string hit = checkExtensions(fs::path(resolvedDiffuse.substr(0, pos) + targetTag + resolvedDiffuse.substr(pos + 5)));
        if (!hit.empty()) return hit;
    }
    return "";
}

void ensureStaticMeshBuffers(const ModelMesh& mesh) {
    if (mesh.gpuBuffersBuilt || mesh.hasBones || !GLAD_GL_VERSION_3_3) return;
    mesh.gpuBuffersBuilt = true;
    if (mesh.positions.empty() || mesh.indices.empty()) return;

    glGenBuffers(1, &mesh.vboPos);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vboPos);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.positions.size() * sizeof(float)),
                 mesh.positions.data(), GL_STATIC_DRAW);

    if (!mesh.normals.empty()) {
        glGenBuffers(1, &mesh.vboNorm);
        glBindBuffer(GL_ARRAY_BUFFER, mesh.vboNorm);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.normals.size() * sizeof(float)),
                     mesh.normals.data(), GL_STATIC_DRAW);
    }

    if (!mesh.texCoords.empty()) {
        glGenBuffers(1, &mesh.vboUV);
        glBindBuffer(GL_ARRAY_BUFFER, mesh.vboUV);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.texCoords.size() * sizeof(float)),
                     mesh.texCoords.data(), GL_STATIC_DRAW);
    }

    if (mesh.hasVertexColors && !mesh.colors.empty()) {
        glGenBuffers(1, &mesh.vboCol);
        glBindBuffer(GL_ARRAY_BUFFER, mesh.vboCol);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.colors.size() * sizeof(float)),
                     mesh.colors.data(), GL_STATIC_DRAW);
    }

    glGenBuffers(1, &mesh.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(unsigned int)),
                 mesh.indices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void drawMeshArray(const ModelMesh& mesh, const ModelMaterial* mat, const ModelTransform& xform,
                   const float* positions, const float* normals, bool allowStaticVBO) {
    const bool shaderActive = isUnderwaterShaderActive();
    const bool hasAnyTex = mat && (mat->diffuseTexId != 0 || mat->normalTexId != 0 || mat->armTexId != 0);

    bool useVBO = false;
    if (allowStaticVBO && !mesh.hasBones && GLAD_GL_VERSION_3_3) {
        ensureStaticMeshBuffers(mesh);
        useVBO = (mesh.vboPos != 0 && mesh.ibo != 0);
    }

    if (shaderActive) {
        if (GLAD_GL_VERSION_3_3) {
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, mat ? mat->armTexId : 0);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, mat ? mat->normalTexId : 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, mat ? mat->diffuseTexId : 0);
        }
        if (hasAnyTex && !mesh.texCoords.empty()) {
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            if (useVBO && mesh.vboUV != 0) {
                glBindBuffer(GL_ARRAY_BUFFER, mesh.vboUV);
                glTexCoordPointer(2, GL_FLOAT, 0, nullptr);
            } else {
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glTexCoordPointer(2, GL_FLOAT, 0, mesh.texCoords.data());
            }
        } else {
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        }

        const float tint[3] = { xform.tintR, xform.tintG, xform.tintB };
        const float fallbackDif[4] = { 0.85f, 0.85f, 0.85f, 1.0f };
        const float* baseDif = mat ? mat->diffuse : fallbackDif;
        float specStrength = mat
            ? std::max(0.18f, std::min(0.65f, (mat->specular[0] + mat->specular[1] + mat->specular[2]) / 3.0f + 0.16f))
            : 0.22f;
        setUnderwaterMaterialUniforms(
            mat && mat->diffuseTexId != 0,
            mat && mat->normalTexId != 0,
            mat && mat->armTexId != 0,
            tint,
            baseDif,
            specStrength,
            -1.0f,
            mat ? mat->auxMapMode : 0);
    } else if (mat) {
        GLfloat amb[4] = { mat->ambient[0] * xform.tintR, mat->ambient[1] * xform.tintG,
                           mat->ambient[2] * xform.tintB, mat->ambient[3] };
        GLfloat dif[4] = { mat->diffuse[0] * xform.tintR, mat->diffuse[1] * xform.tintG,
                           mat->diffuse[2] * xform.tintB, mat->diffuse[3] };
        glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
        glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, mat->specular);
        glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, mat->shininess);

        if (mat->diffuseTexId != 0) {
            glEnable(GL_TEXTURE_2D);
            glEnable(GL_ALPHA_TEST);
            glAlphaFunc(GL_GREATER, 0.25f);
            glBindTexture(GL_TEXTURE_2D, mat->diffuseTexId);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            if (useVBO && mesh.vboUV != 0) {
                glBindBuffer(GL_ARRAY_BUFFER, mesh.vboUV);
                glTexCoordPointer(2, GL_FLOAT, 0, nullptr);
            } else {
                if (GLAD_GL_VERSION_3_3) glBindBuffer(GL_ARRAY_BUFFER, 0);
                glTexCoordPointer(2, GL_FLOAT, 0, mesh.texCoords.data());
            }
        } else {
            glDisable(GL_ALPHA_TEST);
            glDisable(GL_TEXTURE_2D);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        }
    } else {
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_TEXTURE_2D);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }

    if (mesh.hasVertexColors) {
        glEnable(GL_COLOR_MATERIAL);
        glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
        glEnableClientState(GL_COLOR_ARRAY);
        if (useVBO && mesh.vboCol != 0) {
            glBindBuffer(GL_ARRAY_BUFFER, mesh.vboCol);
            glColorPointer(4, GL_FLOAT, 0, nullptr);
        } else {
            if (GLAD_GL_VERSION_3_3) glBindBuffer(GL_ARRAY_BUFFER, 0);
            glColorPointer(4, GL_FLOAT, 0, mesh.colors.data());
        }
    } else {
        glDisableClientState(GL_COLOR_ARRAY);
        glDisable(GL_COLOR_MATERIAL);
    }

    if (useVBO) {
        glBindBuffer(GL_ARRAY_BUFFER, mesh.vboPos);
        glVertexPointer(3, GL_FLOAT, 0, nullptr);
        if (mesh.vboNorm != 0) {
            glBindBuffer(GL_ARRAY_BUFFER, mesh.vboNorm);
            glNormalPointer(GL_FLOAT, 0, nullptr);
        } else {
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glNormalPointer(GL_FLOAT, 0, normals);
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ibo);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.indices.size()), GL_UNSIGNED_INT, nullptr);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    } else {
        if (GLAD_GL_VERSION_3_3) {
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        }
        glVertexPointer(3, GL_FLOAT, 0, positions);
        glNormalPointer(GL_FLOAT, 0, normals);
        glDrawElements(GL_TRIANGLES,
                       static_cast<GLsizei>(mesh.indices.size()),
                       GL_UNSIGNED_INT,
                       mesh.indices.data());
    }
}

} // namespace

ModelManager::~ModelManager() {
    clear(false);
}

void ModelManager::clear(bool glContextValid) {
    if (glContextValid) {
        if (GLAD_GL_VERSION_3_3) {
            for (auto& kv : m_models) {
                for (ModelMesh& mesh : kv.second.meshes) {
                    if (mesh.vboPos)  glDeleteBuffers(1, &mesh.vboPos);
                    if (mesh.vboNorm) glDeleteBuffers(1, &mesh.vboNorm);
                    if (mesh.vboUV)   glDeleteBuffers(1, &mesh.vboUV);
                    if (mesh.vboCol)  glDeleteBuffers(1, &mesh.vboCol);
                    if (mesh.ibo)     glDeleteBuffers(1, &mesh.ibo);
                    mesh.vboPos = mesh.vboNorm = mesh.vboUV = mesh.vboCol = mesh.ibo = 0;
                    mesh.gpuBuffersBuilt = false;
                }
            }
        }
        for (const auto& kv : m_textures) {
            if (kv.second != 0) {
                glDeleteTextures(1, &kv.second);
            }
        }
    }
    m_textures.clear();
    m_models.clear();
}

GLuint ModelManager::createGLTextureRGBA(const unsigned char* pixels, int width, int height) {
    if (!pixels || width <= 0 || height <= 0) return 0;

    GLuint texId = 0;
    glGenTextures(1, &texId);
    glBindTexture(GL_TEXTURE_2D, texId);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texId;
}

GLuint ModelManager::loadTexture(const std::string& path) {
    std::string resolved = resolveExistingPath(path);
    if (!fs::exists(resolved)) {
        std::cerr << "[ModelManager] Warning: texture file not found: " << path << "\n";
        return 0;
    }
    return loadTextureFromFile(resolved);
}

GLuint ModelManager::loadTextureFromFile(const std::string& resolvedPath) {
    if (resolvedPath.empty()) return 0;

    auto it = m_textures.find(resolvedPath);
    if (it != m_textures.end()) {
        return it->second;
    }

    int w = 0, h = 0, channels = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* data = stbi_load(resolvedPath.c_str(), &w, &h, &channels, 4);
    if (!data) {
        std::cerr << "[ModelManager] Warning: failed to load texture '"
                  << resolvedPath << "' (" << stbi_failure_reason() << ")\n";
        m_textures[resolvedPath] = 0;
        return 0;
    }

    GLuint texId = createGLTextureRGBA(data, w, h);
    stbi_image_free(data);

    m_textures[resolvedPath] = texId;
    return texId;
}

const LoadedModel* ModelManager::loadModel(const std::string& path, bool bakeStaticTransforms) {
    std::string resolved = resolveExistingPath(path);
    std::string cacheKey = resolved + (bakeStaticTransforms ? "#static" : "#skinned");
    auto cacheIt = m_models.find(cacheKey);
    if (cacheIt != m_models.end()) {
        return cacheIt->second.valid ? &cacheIt->second : nullptr;
    }

    LoadedModel model;
    model.path = resolved;

    if (!fs::exists(resolved)) {
        std::cerr << "[ModelManager] Error: model file not found: " << path << "\n";
        m_models[cacheKey] = model;
        return nullptr;
    }

    Assimp::Importer importer;
    unsigned int flags = aiProcess_Triangulate |
                         aiProcess_GenSmoothNormals |
                         aiProcess_JoinIdenticalVertices |
                         aiProcess_FlipUVs |
                         aiProcess_LimitBoneWeights;
    if (bakeStaticTransforms) {
        flags |= aiProcess_PreTransformVertices;
    }

    const aiScene* scene = importer.ReadFile(resolved, flags);
    if (!scene || !scene->HasMeshes() || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE)) {
        std::cerr << "[ModelManager] Assimp import failed for '" << resolved
                  << "': " << importer.GetErrorString() << "\n";
        m_models[cacheKey] = model;
        return nullptr;
    }

    fs::path modelDir = fs::path(resolved).parent_path();

    // Load materials & associated diffuse/baseColor textures
    model.materials.resize(scene->mNumMaterials);
    for (unsigned int m = 0; m < scene->mNumMaterials; ++m) {
        const aiMaterial* aiMat = scene->mMaterials[m];
        ModelMaterial& dstMat = model.materials[m];

        aiColor4D col;
        if (aiMat->Get(AI_MATKEY_COLOR_DIFFUSE, col) == AI_SUCCESS ||
            aiMat->Get(AI_MATKEY_BASE_COLOR, col) == AI_SUCCESS) {
            dstMat.diffuse[0] = col.r;
            dstMat.diffuse[1] = col.g;
            dstMat.diffuse[2] = col.b;
            dstMat.diffuse[3] = col.a;
        }
        if (aiMat->Get(AI_MATKEY_COLOR_AMBIENT, col) == AI_SUCCESS) {
            dstMat.ambient[0] = col.r;
            dstMat.ambient[1] = col.g;
            dstMat.ambient[2] = col.b;
            dstMat.ambient[3] = col.a;
        } else {
            dstMat.ambient[0] = dstMat.diffuse[0] * 0.45f;
            dstMat.ambient[1] = dstMat.diffuse[1] * 0.45f;
            dstMat.ambient[2] = dstMat.diffuse[2] * 0.45f;
        }
        if (aiMat->Get(AI_MATKEY_COLOR_SPECULAR, col) == AI_SUCCESS) {
            dstMat.specular[0] = col.r;
            dstMat.specular[1] = col.g;
            dstMat.specular[2] = col.b;
            dstMat.specular[3] = col.a;
        }
        float shine = 12.0f;
        if (aiMat->Get(AI_MATKEY_SHININESS, shine) == AI_SUCCESS && shine > 0.0f) {
            dstMat.shininess = std::min(shine, 128.0f);
        }
        int twoSided = 0;
        if (aiMat->Get(AI_MATKEY_TWOSIDED, twoSided) == AI_SUCCESS) {
            dstMat.doubleSided = (twoSided != 0);
        }

        auto loadAiOrSiblingTex = [&](const aiString& rawPath) -> GLuint {
            const aiTexture* embedded = scene->GetEmbeddedTexture(rawPath.C_Str());
            if (embedded && embedded->mHeight == 0 && embedded->pcData) {
                std::string embKey = resolved + "#" + rawPath.C_Str();
                auto texIt = m_textures.find(embKey);
                if (texIt != m_textures.end()) return texIt->second;
                int w = 0, h = 0, ch = 0;
                stbi_set_flip_vertically_on_load(0);
                unsigned char* px = stbi_load_from_memory(
                    reinterpret_cast<const unsigned char*>(embedded->pcData),
                    static_cast<int>(embedded->mWidth), &w, &h, &ch, 4);
                GLuint id = 0;
                if (px) {
                    id = createGLTextureRGBA(px, w, h);
                    stbi_image_free(px);
                }
                m_textures[embKey] = id;
                return id;
            }
            std::string resolvedTex = resolveTexturePath(modelDir, rawPath.C_Str());
            if (resolvedTex.empty()) return 0;
            return loadTextureFromFile(resolvedTex);
        };

        std::string resolvedDiffuse;
        aiString texPath;
        if (getMaterialTexturePath(aiMat, texPath)) {
            const aiTexture* embedded = scene->GetEmbeddedTexture(texPath.C_Str());
            if (embedded) {
                dstMat.diffuseTexId = loadAiOrSiblingTex(texPath);
            } else {
                resolvedDiffuse = resolveTexturePath(modelDir, texPath.C_Str());
                if (resolvedDiffuse.empty()) {
                    std::cerr << "[ModelManager] Warning: missing texture '"
                              << texPath.C_Str() << "' referenced by '" << resolved << "'\n";
                } else {
                    dstMat.diffuseTexId = loadTextureFromFile(resolvedDiffuse);
                }
            }
        }

        // Normal map (Assimp NORMALS / NORMAL_CAMERA or Poly Haven sibling *_nor_gl_*)
        const aiTextureType normTypes[] = { aiTextureType_NORMALS, aiTextureType_NORMAL_CAMERA };
        aiString normPath;
        if (getFirstTextureOfTypes(aiMat, normTypes, 2, normPath)) {
            dstMat.normalTexId = loadAiOrSiblingTex(normPath);
        }
        if (dstMat.normalTexId == 0 && !resolvedDiffuse.empty()) {
            std::string sibNorm = findSiblingMapPath(resolvedDiffuse, "_nor_gl");
            if (!sibNorm.empty()) dstMat.normalTexId = loadTextureFromFile(sibNorm);
        }

        // Packed ARM / Roughness / AO map resolution with mode tagging
        if (!resolvedDiffuse.empty()) {
            std::string sibArm = findSiblingMapPath(resolvedDiffuse, "_arm");
            if (!sibArm.empty()) {
                dstMat.armTexId = loadTextureFromFile(sibArm);
                dstMat.auxMapMode = (dstMat.armTexId != 0) ? 1 : 0;
            } else {
                std::string sibRough = findSiblingMapPath(resolvedDiffuse, "_rough");
                if (!sibRough.empty()) {
                    dstMat.armTexId = loadTextureFromFile(sibRough);
                    dstMat.auxMapMode = (dstMat.armTexId != 0) ? 2 : 0;
                }
            }
        }
        if (dstMat.armTexId == 0) {
            const aiTextureType pbrTypes[] = {
                aiTextureType_DIFFUSE_ROUGHNESS, aiTextureType_METALNESS, aiTextureType_UNKNOWN
            };
            aiString armPath;
            if (getFirstTextureOfTypes(aiMat, pbrTypes, 3, armPath)) {
                dstMat.armTexId = loadAiOrSiblingTex(armPath);
                dstMat.auxMapMode = (dstMat.armTexId != 0) ? 1 : 0;
            }
        }
        if (dstMat.armTexId == 0) {
            const aiTextureType aoTypes[] = { aiTextureType_AMBIENT_OCCLUSION, aiTextureType_LIGHTMAP };
            aiString aoPath;
            if (getFirstTextureOfTypes(aiMat, aoTypes, 2, aoPath)) {
                dstMat.armTexId = loadAiOrSiblingTex(aoPath);
                dstMat.auxMapMode = (dstMat.armTexId != 0) ? 3 : 0;
            }
        }
    }

    // Extract meshes, bone weights, and AABB
    V3 bMin = {  FLT_MAX,  FLT_MAX,  FLT_MAX };
    V3 bMax = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

    model.meshes.reserve(scene->mNumMeshes);
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
        const aiMesh* aiM = scene->mMeshes[i];
        if (!aiM || aiM->mNumVertices == 0) continue;

        ModelMesh mesh;
        mesh.materialIndex = aiM->mMaterialIndex;
        mesh.positions.resize(aiM->mNumVertices * 3);
        mesh.normals.resize(aiM->mNumVertices * 3);
        mesh.texCoords.resize(aiM->mNumVertices * 2);

        for (unsigned int v = 0; v < aiM->mNumVertices; ++v) {
            const aiVector3D& pos = aiM->mVertices[v];
            mesh.positions[v * 3 + 0] = pos.x;
            mesh.positions[v * 3 + 1] = pos.y;
            mesh.positions[v * 3 + 2] = pos.z;

            bMin.x = std::min(bMin.x, pos.x); bMin.y = std::min(bMin.y, pos.y); bMin.z = std::min(bMin.z, pos.z);
            bMax.x = std::max(bMax.x, pos.x); bMax.y = std::max(bMax.y, pos.y); bMax.z = std::max(bMax.z, pos.z);

            if (aiM->HasNormals()) {
                mesh.normals[v * 3 + 0] = aiM->mNormals[v].x;
                mesh.normals[v * 3 + 1] = aiM->mNormals[v].y;
                mesh.normals[v * 3 + 2] = aiM->mNormals[v].z;
            } else {
                mesh.normals[v * 3 + 0] = 0.0f;
                mesh.normals[v * 3 + 1] = 1.0f;
                mesh.normals[v * 3 + 2] = 0.0f;
            }

            if (aiM->HasTextureCoords(0)) {
                mesh.texCoords[v * 2 + 0] = aiM->mTextureCoords[0][v].x;
                mesh.texCoords[v * 2 + 1] = aiM->mTextureCoords[0][v].y;
            } else {
                mesh.texCoords[v * 2 + 0] = 0.0f;
                mesh.texCoords[v * 2 + 1] = 0.0f;
            }
        }

        if (aiM->HasVertexColors(0)) {
            mesh.hasVertexColors = true;
            mesh.colors.resize(aiM->mNumVertices * 4);
            for (unsigned int v = 0; v < aiM->mNumVertices; ++v) {
                const aiColor4D& c = aiM->mColors[0][v];
                mesh.colors[v * 4 + 0] = c.r;
                mesh.colors[v * 4 + 1] = c.g;
                mesh.colors[v * 4 + 2] = c.b;
                mesh.colors[v * 4 + 3] = c.a;
            }
        }

        if (!bakeStaticTransforms && aiM->HasBones()) {
            mesh.hasBones = true;
            mesh.boneIds.assign(aiM->mNumVertices * 4, -1);
            mesh.boneWeights.assign(aiM->mNumVertices * 4, 0.0f);

            for (unsigned int b = 0; b < aiM->mNumBones; ++b) {
                const aiBone* aiB = aiM->mBones[b];
                std::string bName = aiB->mName.C_Str();
                int boneIdx = -1;
                auto bit = model.boneMap.find(bName);
                if (bit == model.boneMap.end()) {
                    boneIdx = static_cast<int>(model.bones.size());
                    BoneInfo bi;
                    bi.name = bName;
                    copyAiMat(aiB->mOffsetMatrix, bi.offsetMat);
                    model.bones.push_back(bi);
                    model.boneMap[bName] = boneIdx;
                } else {
                    boneIdx = bit->second;
                }

                for (unsigned int w = 0; w < aiB->mNumWeights; ++w) {
                    unsigned int vId = aiB->mWeights[w].mVertexId;
                    float weight     = aiB->mWeights[w].mWeight;
                    if (vId >= aiM->mNumVertices || weight <= 0.0f) continue;

                    for (int slot = 0; slot < 4; ++slot) {
                        if (mesh.boneIds[vId * 4 + slot] < 0) {
                            mesh.boneIds[vId * 4 + slot]     = boneIdx;
                            mesh.boneWeights[vId * 4 + slot] = weight;
                            break;
                        }
                    }
                }
            }

            // Normalize vertex bone weights so sum == 1.0
            for (unsigned int v = 0; v < aiM->mNumVertices; ++v) {
                float sum = 0.0f;
                for (int s = 0; s < 4; ++s) sum += mesh.boneWeights[v * 4 + s];
                if (sum > 1e-6f) {
                    for (int s = 0; s < 4; ++s) mesh.boneWeights[v * 4 + s] /= sum;
                }
            }
        }

        mesh.indices.reserve(aiM->mNumFaces * 3);
        for (unsigned int f = 0; f < aiM->mNumFaces; ++f) {
            const aiFace& face = aiM->mFaces[f];
            if (face.mNumIndices == 3) {
                mesh.indices.push_back(face.mIndices[0]);
                mesh.indices.push_back(face.mIndices[1]);
                mesh.indices.push_back(face.mIndices[2]);
            }
        }

        if (!mesh.indices.empty()) {
            model.meshes.push_back(std::move(mesh));
        }
    }

    if (model.meshes.empty()) {
        std::cerr << "[ModelManager] Error: no triangle meshes loaded from " << resolved << "\n";
        m_models[cacheKey] = model;
        return nullptr;
    }

    // Build skeleton node hierarchy & animation clips if unbaked
    if (!bakeStaticTransforms && scene->mRootNode) {
        aiMatrix4x4 rootInv = scene->mRootNode->mTransformation;
        rootInv.Inverse();
        copyAiMat(rootInv, model.rootInverseMat);

        buildNodeTree(scene->mRootNode, -1, model);
        model.hasSkeleton = !model.bones.empty();

        for (unsigned int a = 0; a < scene->mNumAnimations; ++a) {
            const aiAnimation* aiA = scene->mAnimations[a];
            AnimClip clip;
            clip.name = aiA->mName.C_Str();
            clip.durationTicks  = aiA->mDuration;
            clip.ticksPerSecond = (aiA->mTicksPerSecond > 0.0) ? aiA->mTicksPerSecond : 24.0;

            for (unsigned int c = 0; c < aiA->mNumChannels; ++c) {
                const aiNodeAnim* aiC = aiA->mChannels[c];
                auto nIt = model.nodeMap.find(aiC->mNodeName.C_Str());
                if (nIt == model.nodeMap.end()) continue;

                AnimChannel ch;
                ch.nodeIndex = nIt->second;

                ch.posKeys.reserve(aiC->mNumPositionKeys);
                for (unsigned int k = 0; k < aiC->mNumPositionKeys; ++k) {
                    const aiVectorKey& vk = aiC->mPositionKeys[k];
                    ch.posKeys.push_back({ vk.mTime, vk.mValue.x, vk.mValue.y, vk.mValue.z });
                }

                ch.rotKeys.reserve(aiC->mNumRotationKeys);
                for (unsigned int k = 0; k < aiC->mNumRotationKeys; ++k) {
                    const aiQuatKey& qk = aiC->mRotationKeys[k];
                    ch.rotKeys.push_back({ qk.mTime, qk.mValue.w, qk.mValue.x, qk.mValue.y, qk.mValue.z });
                }

                ch.scaleKeys.reserve(aiC->mNumScalingKeys);
                for (unsigned int k = 0; k < aiC->mNumScalingKeys; ++k) {
                    const aiVectorKey& sk = aiC->mScalingKeys[k];
                    ch.scaleKeys.push_back({ sk.mTime, sk.mValue.x, sk.mValue.y, sk.mValue.z });
                }

                int chIdx = static_cast<int>(clip.channels.size());
                clip.nodeToChannel[ch.nodeIndex] = chIdx;
                clip.channels.push_back(std::move(ch));
            }
            model.animations.push_back(std::move(clip));
        }
    }

    model.boundsMin = bMin;
    model.boundsMax = bMax;
    model.valid = true;

    auto inserted = m_models.emplace(cacheKey, std::move(model));
    const LoadedModel& saved = inserted.first->second;
    std::cout << "[ModelManager] Loaded '" << resolved << "' ("
              << saved.meshes.size() << " mesh(es), bones=" << saved.bones.size()
              << ", anims=" << saved.animations.size()
              << ", bounds ["
              << saved.boundsMin.x << "," << saved.boundsMin.y << "," << saved.boundsMin.z
              << "]..["
              << saved.boundsMax.x << "," << saved.boundsMax.y << "," << saved.boundsMax.z << "])\n";
    return &saved;
}

int ModelManager::findAnimationIndex(const LoadedModel* model, const std::string& nameSubstr) const {
    if (!model || model->animations.empty()) return -1;
    std::string needle = toLowerCopy(nameSubstr);
    for (int i = 0; i < static_cast<int>(model->animations.size()); ++i) {
        if (toLowerCopy(model->animations[i].name).find(needle) != std::string::npos) {
            return i;
        }
    }
    return -1;
}

void ModelManager::evaluatePose(const LoadedModel* model, const SkinnedPoseState& pose,
                                std::vector<float>& outBoneMatrices16,
                                std::vector<float>* outNodeWorldMatrices16) const {
    if (!model || !model->valid || model->nodes.empty()) return;

    const size_t nCount = model->nodes.size();
    const size_t bCount = model->bones.size();
    outBoneMatrices16.resize(bCount * 16);

    std::vector<float> nodeGlobal(nCount * 16);

    auto sampleClip = [&](int clipIdx, double timeSec, int nodeIdx,
                          aiVector3D& pos, aiQuaternion& rot, aiVector3D& scl) -> bool {
        if (clipIdx < 0 || clipIdx >= static_cast<int>(model->animations.size())) return false;
        const AnimClip& clip = model->animations[clipIdx];
        auto chIt = clip.nodeToChannel.find(nodeIdx);
        if (chIt == clip.nodeToChannel.end()) return false;

        double ticks = (clip.durationTicks > 1e-6)
            ? std::fmod(std::max(0.0, timeSec) * clip.ticksPerSecond, clip.durationTicks)
            : 0.0;
        const AnimChannel& ch = clip.channels[chIt->second];
        pos = ch.posKeys.empty()   ? pos : interpVec(ch.posKeys, ticks);
        rot = ch.rotKeys.empty()   ? rot : interpQuat(ch.rotKeys, ticks);
        scl = ch.scaleKeys.empty() ? scl : interpVec(ch.scaleKeys, ticks);
        return true;
    };

    for (size_t n = 0; n < nCount; ++n) {
        const AnimNode& node = model->nodes[n];
        float localM[16];
        std::memcpy(localM, node.localMat, sizeof(float) * 16);

        bool hasClipA = (pose.clipA >= 0 && pose.clipA < static_cast<int>(model->animations.size()));
        bool hasClipB = (pose.clipB >= 0 && pose.clipB < static_cast<int>(model->animations.size()) && pose.blend > 0.001f);

        if (hasClipA || hasClipB) {
            aiVector3D baseP, baseS;
            aiQuaternion baseR;
            decomposeTRS(node.localMat, baseP, baseR, baseS);

            aiVector3D pA = baseP, sA = baseS; aiQuaternion rA = baseR;
            bool gotA = sampleClip(pose.clipA, pose.timeA, static_cast<int>(n), pA, rA, sA);

            if (hasClipB) {
                aiVector3D pB = baseP, sB = baseS; aiQuaternion rB = baseR;
                bool gotB = sampleClip(pose.clipB, pose.timeB, static_cast<int>(n), pB, rB, sB);
                if (gotA || gotB) {
                    float t = clamp01(pose.blend);
                    aiVector3D pOut = pA + (pB - pA) * t;
                    aiVector3D sOut = sA + (sB - sA) * t;
                    aiQuaternion rOut;
                    aiQuaternion::Interpolate(rOut, rA, rB, t);
                    rOut.Normalize();
                    matFromTRS(pOut, rOut, sOut, localM);
                }
            } else if (gotA) {
                matFromTRS(pA, rA, sA, localM);
            }
        }

        // Apply optional procedural bone overrides (e.g., Head look, Arm point/photo)
        for (const BoneOverride& ov : pose.overrides) {
            if (ov.weight > 0.001f && node.name == ov.boneName) {
                float ovM[16];
                matFromEulerDeg(ov.rotXDeg * ov.weight, ov.rotYDeg * ov.weight, ov.rotZDeg * ov.weight, ovM);
                matMul(localM, ovM, localM);
            }
        }

        if (node.parentIndex >= 0) {
            matMul(&nodeGlobal[node.parentIndex * 16], localM, &nodeGlobal[n * 16]);
        } else {
            std::memcpy(&nodeGlobal[n * 16], localM, sizeof(float) * 16);
        }

        if (node.boneIndex >= 0) {
            float temp[16];
            matMul(model->rootInverseMat, &nodeGlobal[n * 16], temp);
            matMul(temp, model->bones[node.boneIndex].offsetMat,
                   &outBoneMatrices16[node.boneIndex * 16]);
        }
    }

    if (outNodeWorldMatrices16) {
        *outNodeWorldMatrices16 = std::move(nodeGlobal);
    }
}

void ModelManager::drawModel(const LoadedModel* model, const ModelTransform& xform) const {
    if (!model || !model->valid) return;

    glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT);
    glEnable(GL_LIGHTING);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glPushMatrix();
    glTranslatef(xform.x, xform.y, xform.z);
    glRotatef(xform.rotY, 0.0f, 1.0f, 0.0f);
    glRotatef(xform.rotX, 1.0f, 0.0f, 0.0f);
    glRotatef(xform.rotZ, 0.0f, 0.0f, 1.0f);
    glScalef(xform.scaleX, xform.scaleY, xform.scaleZ);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);

    for (const ModelMesh& mesh : model->meshes) {
        const ModelMaterial* mat = (mesh.materialIndex < model->materials.size())
            ? &model->materials[mesh.materialIndex]
            : nullptr;
        drawMeshArray(mesh, mat, xform, mesh.positions.data(), mesh.normals.data(), true);
    }

    glDisableClientState(GL_COLOR_ARRAY);
    glDisable(GL_COLOR_MATERIAL);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glBindTexture(GL_TEXTURE_2D, 0);

    glPopMatrix();
    glPopAttrib();
}

void ModelManager::drawSkinnedModel(const LoadedModel* model, const ModelTransform& xform,
                                    const std::vector<float>& boneMatrices16) const {
    if (!model || !model->valid) return;
    if (!model->hasSkeleton || boneMatrices16.size() < model->bones.size() * 16) {
        drawModel(model, xform);
        return;
    }

    glPushAttrib(GL_ENABLE_BIT | GL_LIGHTING_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT);
    glEnable(GL_LIGHTING);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glPushMatrix();
    glTranslatef(xform.x, xform.y, xform.z);
    glRotatef(xform.rotY, 0.0f, 1.0f, 0.0f);
    glRotatef(xform.rotX, 1.0f, 0.0f, 0.0f);
    glRotatef(xform.rotZ, 0.0f, 0.0f, 1.0f);
    glScalef(xform.scaleX, xform.scaleY, xform.scaleZ);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);

    static std::vector<float> skinnedPos;
    static std::vector<float> skinnedNorm;

    for (const ModelMesh& mesh : model->meshes) {
        const ModelMaterial* mat = (mesh.materialIndex < model->materials.size())
            ? &model->materials[mesh.materialIndex]
            : nullptr;

        if (!mesh.hasBones) {
            drawMeshArray(mesh, mat, xform, mesh.positions.data(), mesh.normals.data(), true);
            continue;
        }

        const size_t vCount = mesh.positions.size() / 3;
        skinnedPos.resize(vCount * 3);
        skinnedNorm.resize(vCount * 3);

        for (size_t v = 0; v < vCount; ++v) {
            const float px = mesh.positions[v * 3 + 0];
            const float py = mesh.positions[v * 3 + 1];
            const float pz = mesh.positions[v * 3 + 2];
            const float nx = mesh.normals[v * 3 + 0];
            const float ny = mesh.normals[v * 3 + 1];
            const float nz = mesh.normals[v * 3 + 2];

            float outPx = 0.0f, outPy = 0.0f, outPz = 0.0f;
            float outNx = 0.0f, outNy = 0.0f, outNz = 0.0f;
            bool anyBone = false;

            for (int s = 0; s < 4; ++s) {
                int bId = mesh.boneIds[v * 4 + s];
                float w = mesh.boneWeights[v * 4 + s];
                if (bId < 0 || w <= 0.0f) continue;

                anyBone = true;
                const float* m = &boneMatrices16[static_cast<size_t>(bId) * 16];
                outPx += w * (m[0] * px + m[1] * py + m[2] * pz + m[3]);
                outPy += w * (m[4] * px + m[5] * py + m[6] * pz + m[7]);
                outPz += w * (m[8] * px + m[9] * py + m[10] * pz + m[11]);

                outNx += w * (m[0] * nx + m[1] * ny + m[2] * nz);
                outNy += w * (m[4] * nx + m[5] * ny + m[6] * nz);
                outNz += w * (m[8] * nx + m[9] * ny + m[10] * nz);
            }

            if (!anyBone) {
                outPx = px; outPy = py; outPz = pz;
                outNx = nx; outNy = ny; outNz = nz;
            } else {
                float nl = std::sqrt(outNx * outNx + outNy * outNy + outNz * outNz);
                if (nl > 1e-5f) { outNx /= nl; outNy /= nl; outNz /= nl; }
            }

            skinnedPos[v * 3 + 0]  = outPx;
            skinnedPos[v * 3 + 1]  = outPy;
            skinnedPos[v * 3 + 2]  = outPz;
            skinnedNorm[v * 3 + 0] = outNx;
            skinnedNorm[v * 3 + 1] = outNy;
            skinnedNorm[v * 3 + 2] = outNz;
        }

        drawMeshArray(mesh, mat, xform, skinnedPos.data(), skinnedNorm.data(), false);
    }

    glDisableClientState(GL_COLOR_ARRAY);
    glDisable(GL_COLOR_MATERIAL);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glBindTexture(GL_TEXTURE_2D, 0);

    glPopMatrix();
    glPopAttrib();
}

ModelManager& getModelManager() {
    static ModelManager instance;
    return instance;
}
