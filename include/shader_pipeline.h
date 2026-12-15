#pragma once

#include <glad/glad.h>

struct ShaderFrameParams {
    float timeSec          = 0.0f;
    float dayFactor        = 1.0f;
    float waterLevel       = 14.0f;
    float camX             = 0.0f;
    float camY             = 1.7f;
    float camZ             = 15.0f;
    float fogColor[3]      = { 0.03f, 0.14f, 0.28f };
    float sunDir[3]        = { 0.28f, 1.00f, 0.22f };
    float sunColor[3]      = { 0.92f, 0.98f, 1.00f };
    float skyAmbient[3]    = { 0.18f, 0.42f, 0.56f };
    float groundAmbient[3] = { 0.09f, 0.14f, 0.16f };
    float viewMat16[16]    = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };
    float viewInvMat16[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };
};

// Initializes GLSL 3.30 compatibility shaders after gladLoadGL().
bool initShaders();
void shutdownShaders();

bool areShadersReady();
bool isShaderRenderingEnabled();
void setShaderRenderingEnabled(bool enabled);
bool isUnderwaterShaderActive();

// Stores per-frame camera, lighting, and inverted view matrix for world-space shading.
void setShaderFrameParams(const ShaderFrameParams& params);

// Helper that computes params.viewInvMat16 from params.viewMat16 (OpenGL column-major).
void computeViewInverseMatrix(const float viewMat16[16], float outInv16[16]);

// Activates underwater PBR-lite shader (normal map + ARM + caustics + Beer-Lambert depth fog).
bool beginUnderwaterShader(bool receiveCaustics,
                           float normalStrength = 1.0f,
                           float defaultRoughness = 0.72f,
                           float causticScale = 0.20f);

// Updates per-mesh / per-surface material uniforms while underwater shader is active.
// auxMapMode: 0=none, 1=packed ARM (R=AO,G=Rough,B=Metal), 2=roughness-only, 3=AO-only.
void setUnderwaterMaterialUniforms(bool hasDiffuse,
                                   bool hasNormal,
                                   bool hasARM,
                                   const float tint[3],
                                   const float baseDiffuse[4],
                                   float specularStrength = 0.25f,
                                   float normalStrength = -1.0f,
                                   int auxMapMode = 1);

// Optional secondary seabed material layer (units 3/4/5) blended via world-space noise.
void setUnderwaterSecondaryBed(bool enabled,
                             bool hasNormal,
                             bool hasRough,
                             float blendScale = 0.08f);

// Gentle underwater current sway for vegetation (roots pinned at baseWorldY).
void setUnderwaterSway(float amplitude, float baseWorldY = -1.0f, float worldHeight = 2.0f);

// Activates the Fresnel + specular + caustic shimmer tunnel glass shader.
bool beginTunnelGlassShader();

// Restores fixed-function pipeline (glUseProgram(0)) and unbinds extra texture units.
void endShader();
