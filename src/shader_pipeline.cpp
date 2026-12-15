#include "shader_pipeline.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <string>

namespace {

GLuint g_underwaterProg = 0;
GLuint g_glassProg      = 0;
bool   g_shadersReady     = false;
bool   g_shadersEnabled   = true;
bool   g_underwaterActive = false;

ShaderFrameParams g_frame;

// Cached uniform locations for UnderwaterMaterialShader
struct UnderwaterLocs {
    GLint uViewInv          = -1;
    GLint uCameraPos        = -1;
    GLint uTime             = -1;
    GLint uDayFactor        = -1;
    GLint uWaterLevel       = -1;
    GLint uFogColor         = -1;
    GLint uSunDir           = -1;
    GLint uSunColor         = -1;
    GLint uSkyAmbient       = -1;
    GLint uGroundAmbient    = -1;
    GLint uTexDiffuse       = -1;
    GLint uTexNormal        = -1;
    GLint uTexARM           = -1;
    GLint uHasDiffuse       = -1;
    GLint uHasNormal        = -1;
    GLint uHasARM           = -1;
    GLint uReceiveCaustics  = -1;
    GLint uNormalStrength   = -1;
    GLint uDefaultRoughness = -1;
    GLint uCausticScale     = -1;
    GLint uTint             = -1;
    GLint uBaseDiffuse      = -1;
    GLint uSpecularStrength = -1;
    GLint uAuxMapMode       = -1;
    GLint uTexBed2Diffuse   = -1;
    GLint uTexBed2Normal    = -1;
    GLint uTexBed2Rough     = -1;
    GLint uHasBed2          = -1;
    GLint uHasBed2Normal    = -1;
    GLint uHasBed2Rough     = -1;
    GLint uBed2Scale        = -1;
    GLint uSwayAmp          = -1;
    GLint uSwayMinY         = -1;
    GLint uSwayHeight       = -1;
} g_uwLoc;

// Cached uniform locations for TunnelGlassShader
struct GlassLocs {
    GLint uViewInv    = -1;
    GLint uCameraPos  = -1;
    GLint uTime       = -1;
    GLint uDayFactor  = -1;
    GLint uWaterLevel = -1;
    GLint uSunDir     = -1;
    GLint uSunColor   = -1;
    GLint uFogColor   = -1;
} g_glLoc;

const char* kUnderwaterVS = R"GLSL(
#version 330 compatibility

uniform mat4  uViewInv;
uniform float uTime;
uniform float uSwayAmp;
uniform float uSwayMinY;
uniform float uSwayHeight;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec2 vTexCoord;
out vec4 vVertexColor;

void main() {
    vec4 baseViewPos = gl_ModelViewMatrix * gl_Vertex;
    vec3 worldPos = (uViewInv * baseViewPos).xyz;

    if (uSwayAmp > 0.0001) {
        float h = clamp((worldPos.y - uSwayMinY) / max(uSwayHeight, 0.25), 0.0, 1.0);
        float bend = h * h;
        float phase = worldPos.x * 0.65 + worldPos.z * 0.55 + uTime * 1.45;
        worldPos.x += sin(phase) * uSwayAmp * bend;
        worldPos.z += cos(phase * 0.83 + 1.1) * (uSwayAmp * 0.72) * bend;
    }

    vWorldPos = worldPos;
    vec4 viewPos = inverse(uViewInv) * vec4(worldPos, 1.0);

    vec3 viewN = gl_NormalMatrix * gl_Normal;
    float nLen = length(viewN);
    vec3 safeViewN = (nLen > 1e-5) ? (viewN / nLen) : vec3(0.0, 1.0, 0.0);
    vWorldNormal = normalize(mat3(uViewInv) * safeViewN);

    vTexCoord = gl_MultiTexCoord0.xy;
    vVertexColor = gl_Color;
    gl_Position = gl_ProjectionMatrix * viewPos;
}
)GLSL";

const char* kUnderwaterFS = R"GLSL(
#version 330 compatibility

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec2 vTexCoord;
in vec4 vVertexColor;

uniform vec3  uCameraPos;
uniform float uTime;
uniform float uDayFactor;
uniform float uWaterLevel;
uniform vec3  uFogColor;
uniform vec3  uSunDir;
uniform vec3  uSunColor;
uniform vec3  uSkyAmbient;
uniform vec3  uGroundAmbient;

uniform sampler2D uTexDiffuse;
uniform sampler2D uTexNormal;
uniform sampler2D uTexARM;
uniform sampler2D uTexBed2Diffuse;
uniform sampler2D uTexBed2Normal;
uniform sampler2D uTexBed2Rough;

uniform int   uHasDiffuse;
uniform int   uHasNormal;
uniform int   uHasARM;
uniform int   uAuxMapMode;
uniform int   uReceiveCaustics;

uniform int   uHasBed2;
uniform int   uHasBed2Normal;
uniform int   uHasBed2Rough;
uniform float uBed2Scale;

uniform float uNormalStrength;
uniform float uDefaultRoughness;
uniform float uCausticScale;
uniform vec3  uTint;
uniform vec4  uBaseDiffuse;
uniform float uSpecularStrength;

out vec4 FragColor;

// Screen-space derivative cotangent TBN (no mesh tangent buffer required)
vec3 perturbFromSample(vec3 N, vec3 worldPos, vec2 uv, vec3 sampledRGB, float strength) {
    vec3 mapN = sampledRGB * 2.0 - 1.0;
    mapN.y = -mapN.y; // OpenGL _nor_gl texture paired with stbi flip=0 UV layout
    mapN.xy *= strength;

    vec3 dp1 = dFdx(worldPos);
    vec3 dp2 = dFdy(worldPos);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);

    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;

    float len2 = max(dot(T, T), dot(B, B));
    if (len2 < 1e-10) {
        return N;
    }
    float invMax = inversesqrt(len2);
    mat3 TBN = mat3(T * invMax, B * invMax, N);
    return normalize(TBN * mapN);
}

// Smooth value-style noise for natural seabed shell/gravel patches
float bedPatchNoise(vec2 p) {
    float a = sin(p.x * 1.17 + cos(p.y * 0.93)) * 0.5 + 0.5;
    float b = cos(p.x * 2.31 - sin(p.y * 2.07 + 1.4)) * 0.5 + 0.5;
    float c = sin((p.x + p.y) * 0.58) * 0.5 + 0.5;
    return clamp(a * 0.45 + b * 0.30 + c * 0.25, 0.0, 1.0);
}

// Smooth dual-layer animated underwater caustic pattern
float computeCaustics(vec3 worldPos, float timeSec) {
    vec2 p = worldPos.xz * (uCausticScale * 3.1) + worldPos.yy * 0.08;

    vec2 p1 = p * 1.25 + vec2(timeSec * 0.28, -timeSec * 0.22);
    float w1 = (sin(p1.x * 2.1 + cos(p1.y * 1.9 + timeSec * 0.75))
              + cos(p1.y * 2.3 - sin(p1.x * 1.7 - timeSec * 0.65))) * 0.5;

    vec2 p2 = mat2(0.8, -0.6, 0.6, 0.8) * (p * 1.65) + vec2(-timeSec * 0.24, timeSec * 0.30);
    float w2 = (sin(p2.x * 2.4 - cos(p2.y * 2.2 + timeSec * 0.85))
              + cos(p2.y * 2.0 + sin(p2.x * 2.1 - timeSec * 0.55))) * 0.5;

    float cellA = pow(clamp(1.0 - abs(w1), 0.0, 1.0), 5.0);
    float cellB = pow(clamp(1.0 - abs(w2), 0.0, 1.0), 5.0);
    return clamp(cellA * 0.65 + cellB * 0.65 + cellA * cellB * 1.4, 0.0, 1.5);
}

void main() {
    vec3 geomN = normalize(vWorldNormal);
    if (!gl_FrontFacing) {
        geomN = -geomN;
    }

    vec4 texSample = (uHasDiffuse != 0) ? texture(uTexDiffuse, vTexCoord) : vec4(1.0);
    if (texSample.a < 0.25) {
        discard;
    }

    vec3 texRGB = texSample.rgb;
    vec3 normSample = (uHasNormal != 0) ? texture(uTexNormal, vTexCoord).xyz : vec3(0.5, 0.5, 1.0);

    float ao        = 1.0;
    float roughness = uDefaultRoughness;
    float metallic  = 0.0;
    if (uHasARM != 0) {
        vec3 aux = texture(uTexARM, vTexCoord).rgb;
        if (uAuxMapMode == 2) {
            roughness = clamp(aux.r, 0.08, 0.98);
        } else if (uAuxMapMode == 3) {
            ao = mix(1.0, clamp(aux.r, 0.0, 1.0), 0.90);
        } else {
            ao        = mix(1.0, clamp(aux.r, 0.0, 1.0), 0.92);
            roughness = clamp(aux.g, 0.08, 0.98);
            metallic  = clamp(aux.b, 0.0, 1.0);
        }
    }

    if (uHasBed2 != 0) {
        vec2 uv2 = vTexCoord * 1.15;
        vec3 b2Diff = texture(uTexBed2Diffuse, uv2).rgb;
        float patchMask = smoothstep(0.36, 0.72, bedPatchNoise(vWorldPos.xz * uBed2Scale));
        // Concentrate shell & coral gravel naturally around outer reef flanks (|x| > 5.5)
        float reefBias = smoothstep(4.2, 8.8, abs(vWorldPos.x));
        float bedMix = clamp(patchMask * (0.35 + 0.65 * reefBias), 0.0, 0.92);

        texRGB = mix(texRGB, b2Diff, bedMix);
        if (uHasBed2Normal != 0) {
            vec3 b2Norm = texture(uTexBed2Normal, uv2).xyz;
            normSample = normalize(mix(normSample, b2Norm, bedMix));
        }
        if (uHasBed2Rough != 0) {
            float b2Rough = clamp(texture(uTexBed2Rough, uv2).r, 0.12, 0.98);
            roughness = mix(roughness, b2Rough, bedMix);
        }
    }

    vec3 albedo = uBaseDiffuse.rgb * texRGB * uTint * vVertexColor.rgb;
    float alpha = uBaseDiffuse.a * texSample.a * vVertexColor.a;

    vec3 N = geomN;
    if ((uHasNormal != 0 || (uHasBed2 != 0 && uHasBed2Normal != 0)) && uNormalStrength > 0.001) {
        N = perturbFromSample(geomN, vWorldPos, vTexCoord, normSample, uNormalStrength);
    }

    vec3 L = normalize(uSunDir);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 H = normalize(L + V);

    float waterDepth = max(0.0, uWaterLevel - vWorldPos.y);

    // Beer-Lambert wavelength-dependent underwater absorption
    vec3 sunAbsorption = exp(-waterDepth * vec3(0.028, 0.011, 0.005));
    vec3 effSunColor = uSunColor * sunAbsorption;

    float NdotL = max(dot(N, L), 0.0);
    float wrapNdotL = clamp((dot(N, L) + 0.18) / 1.18, 0.0, 1.0);

    // Hemisphere underwater ambient modulated by texture AO
    float hemi = 0.5 + 0.5 * N.y;
    vec3 ambient = mix(uGroundAmbient, uSkyAmbient, hemi) * (0.28 + 0.72 * ao);

    // Upward depth-brightening from overhead skylight scatter
    float depthScatter = exp(-waterDepth * 0.025);
    vec3 diffuseTerm = effSunColor * (0.14 * wrapNdotL + 0.92 * NdotL) * (0.50 + 0.50 * depthScatter) * (0.55 + 0.45 * ao);

    // Roughness-driven wet underwater Blinn-Phong specular
    float shininess = mix(128.0, 8.0, roughness * roughness);
    float specNorm = mix(0.60, 0.05, roughness) * mix(1.0, 1.6, metallic);
    float spec = pow(max(dot(N, H), 0.0), shininess) * specNorm * uSpecularStrength * (0.25 + 0.75 * NdotL);
    vec3 specColor = mix(effSunColor, albedo * effSunColor, metallic * 0.5) * spec * ao;

    // Animated caustics projected across upward-facing seabed & boulders
    vec3 causticLight = vec3(0.0);
    if (uReceiveCaustics != 0) {
        float cPat = computeCaustics(vWorldPos, uTime);
        float upFacing = smoothstep(-0.08, 0.55, N.y);
        float cDepthFade = exp(-waterDepth * 0.024);
        float cStrength = mix(0.18, 0.95, uDayFactor) * upFacing * cDepthFade;
        vec3 cTint = mix(vec3(0.28, 0.58, 0.88), vec3(0.58, 0.95, 1.00), uDayFactor);
        causticLight = cTint * cPat * cStrength * (0.45 + 0.55 * ao);
    }

    // Subtle Fresnel underwater rim scatter for curved boulders
    float fresnelRim = pow(1.0 - max(dot(N, V), 0.0), 3.2);
    vec3 rimScatter = uSkyAmbient * fresnelRim * 0.24 * (1.0 - roughness * 0.5);

    vec3 litColor = albedo * (ambient + diffuseTerm + causticLight) + specColor + rimScatter;

    // Near-tunnel clear window transitioning smoothly into deep underwater distance fog
    float dist = length(uCameraPos - vWorldPos);
    float fogDist = max(0.0, dist - 5.0);
    float fogDensity = 0.0165;
    float fogFactor = clamp(exp(-pow(fogDist * fogDensity, 2.0)), 0.0, 1.0);
    vec3 finalColor = mix(uFogColor, litColor, fogFactor);

    FragColor = vec4(finalColor, alpha);
}
)GLSL";

const char* kTunnelGlassVS = R"GLSL(
#version 330 compatibility

uniform mat4 uViewInv;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec4 vBaseColor;

void main() {
    vec4 viewPos = gl_ModelViewMatrix * gl_Vertex;
    vWorldPos = (uViewInv * viewPos).xyz;

    vec3 viewN = gl_NormalMatrix * gl_Normal;
    float nLen = length(viewN);
    vec3 safeViewN = (nLen > 1e-5) ? (viewN / nLen) : vec3(0.0, 1.0, 0.0);
    vWorldNormal = normalize(mat3(uViewInv) * safeViewN);

    vBaseColor = gl_Color;
    gl_Position = gl_ProjectionMatrix * viewPos;
}
)GLSL";

const char* kTunnelGlassFS = R"GLSL(
#version 330 compatibility

in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec4 vBaseColor;

uniform vec3  uCameraPos;
uniform float uTime;
uniform float uDayFactor;
uniform float uWaterLevel;
uniform vec3  uSunDir;
uniform vec3  uSunColor;
uniform vec3  uFogColor;

out vec4 FragColor;

float glassCaustics(vec3 p, float t) {
    vec2 uv = p.xz * 0.30 + vec2(p.y * 0.14, 0.0);
    float a = sin(uv.x * 2.4 + t * 0.9 + cos(uv.y * 2.0 - t * 0.7));
    float b = cos(uv.y * 2.2 - t * 0.8 + sin(uv.x * 1.9 + t * 0.6));
    float c = clamp(1.0 - abs(a + b) * 0.45, 0.0, 1.0);
    return pow(c, 4.0);
}

void main() {
    vec3 N = normalize(vWorldNormal);
    if (!gl_FrontFacing) {
        N = -N;
    }
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(uSunDir);
    vec3 H = normalize(L + V);

    // Acrylic aquarium panel Fresnel reflection (Schlick, slightly elevated n=1.49 acrylic)
    float NdotV = max(dot(N, V), 0.0);
    float F0 = 0.06;
    float fresnel = F0 + (1.0 - F0) * pow(1.0 - NdotV, 3.4);

    float spec = pow(max(dot(N, H), 0.0), 110.0) * (0.45 + 0.55 * uDayFactor);
    float caustic = glassCaustics(vWorldPos, uTime) * smoothstep(0.0, 0.85, abs(N.y)) * mix(0.06, 0.24, uDayFactor);

    vec3 deepTint = mix(vec3(0.07, 0.22, 0.36), vec3(0.24, 0.64, 0.82), uDayFactor);
    vec3 edgeTint = mix(vec3(0.22, 0.50, 0.75), vec3(0.58, 0.92, 1.00), uDayFactor);

    vec3 color = mix(vBaseColor.rgb * 0.65 + deepTint * 0.35, edgeTint, fresnel);
    color += uSunColor * spec * 0.95 + vec3(0.45, 0.90, 1.00) * caustic;

    float alpha = clamp(vBaseColor.a * (0.55 + 1.45 * fresnel) + spec * 0.35 + caustic * 0.25,
                        0.07, 0.52);

    // Keep tunnel interior clear while softening very distant exterior glass views
    float camDist = length(uCameraPos - vWorldPos);
    float subtleHaze = clamp(camDist / 90.0, 0.0, 0.22);
    color = mix(color, uFogColor * 1.15, subtleHaze);

    FragColor = vec4(color, alpha);
}
)GLSL";

GLuint compileStage(GLenum type, const char* src, const char* label) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);

    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint logLen = 0;
        glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &logLen);
        std::string log(static_cast<size_t>(std::max(logLen, 1)), '\0');
        glGetShaderInfoLog(sh, logLen, nullptr, &log[0]);
        std::cerr << "[ShaderPipeline] Error compiling " << label << ":\n" << log << "\n";
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

GLuint linkProgram(const char* vsSrc, const char* fsSrc, const char* name) {
    GLuint vs = compileStage(GL_VERTEX_SHADER, vsSrc, (std::string(name) + " VS").c_str());
    if (!vs) return 0;
    GLuint fs = compileStage(GL_FRAGMENT_SHADER, fsSrc, (std::string(name) + " FS").c_str());
    if (!fs) {
        glDeleteShader(vs);
        return 0;
    }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint logLen = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &logLen);
        std::string log(static_cast<size_t>(std::max(logLen, 1)), '\0');
        glGetProgramInfoLog(prog, logLen, nullptr, &log[0]);
        std::cerr << "[ShaderPipeline] Error linking " << name << ":\n" << log << "\n";
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

} // namespace

void computeViewInverseMatrix(const float m[16], float invOut[16]) {
    double inv[16];

    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15]
           + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15]
           - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15]
           + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14]
            - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];

    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15]
           - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15]
           + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15]
           - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14]
            + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];

    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15]
           + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15]
           - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15]
            + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14]
            - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];

    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11]
           - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11]
           + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11]
            - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10]
            + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];

    double det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (std::fabs(det) < 1e-8) {
        std::memset(invOut, 0, sizeof(float) * 16);
        invOut[0] = invOut[5] = invOut[10] = invOut[15] = 1.0f;
        return;
    }

    double invDet = 1.0 / det;
    for (int i = 0; i < 16; ++i) {
        invOut[i] = static_cast<float>(inv[i] * invDet);
    }
}

bool initShaders() {
    shutdownShaders();

    if (!GLAD_GL_VERSION_3_3) {
        std::cerr << "[ShaderPipeline] OpenGL 3.3 entry points unavailable; using fixed-function fallback.\n";
        return false;
    }

    g_underwaterProg = linkProgram(kUnderwaterVS, kUnderwaterFS, "UnderwaterMaterial");
    g_glassProg      = linkProgram(kTunnelGlassVS, kTunnelGlassFS, "TunnelGlass");

    if (!g_underwaterProg || !g_glassProg) {
        shutdownShaders();
        return false;
    }

    g_uwLoc.uViewInv          = glGetUniformLocation(g_underwaterProg, "uViewInv");
    g_uwLoc.uCameraPos        = glGetUniformLocation(g_underwaterProg, "uCameraPos");
    g_uwLoc.uTime             = glGetUniformLocation(g_underwaterProg, "uTime");
    g_uwLoc.uDayFactor        = glGetUniformLocation(g_underwaterProg, "uDayFactor");
    g_uwLoc.uWaterLevel       = glGetUniformLocation(g_underwaterProg, "uWaterLevel");
    g_uwLoc.uFogColor         = glGetUniformLocation(g_underwaterProg, "uFogColor");
    g_uwLoc.uSunDir           = glGetUniformLocation(g_underwaterProg, "uSunDir");
    g_uwLoc.uSunColor         = glGetUniformLocation(g_underwaterProg, "uSunColor");
    g_uwLoc.uSkyAmbient       = glGetUniformLocation(g_underwaterProg, "uSkyAmbient");
    g_uwLoc.uGroundAmbient    = glGetUniformLocation(g_underwaterProg, "uGroundAmbient");
    g_uwLoc.uTexDiffuse       = glGetUniformLocation(g_underwaterProg, "uTexDiffuse");
    g_uwLoc.uTexNormal        = glGetUniformLocation(g_underwaterProg, "uTexNormal");
    g_uwLoc.uTexARM           = glGetUniformLocation(g_underwaterProg, "uTexARM");
    g_uwLoc.uHasDiffuse       = glGetUniformLocation(g_underwaterProg, "uHasDiffuse");
    g_uwLoc.uHasNormal        = glGetUniformLocation(g_underwaterProg, "uHasNormal");
    g_uwLoc.uHasARM           = glGetUniformLocation(g_underwaterProg, "uHasARM");
    g_uwLoc.uReceiveCaustics  = glGetUniformLocation(g_underwaterProg, "uReceiveCaustics");
    g_uwLoc.uNormalStrength   = glGetUniformLocation(g_underwaterProg, "uNormalStrength");
    g_uwLoc.uDefaultRoughness = glGetUniformLocation(g_underwaterProg, "uDefaultRoughness");
    g_uwLoc.uCausticScale     = glGetUniformLocation(g_underwaterProg, "uCausticScale");
    g_uwLoc.uTint             = glGetUniformLocation(g_underwaterProg, "uTint");
    g_uwLoc.uBaseDiffuse      = glGetUniformLocation(g_underwaterProg, "uBaseDiffuse");
    g_uwLoc.uSpecularStrength = glGetUniformLocation(g_underwaterProg, "uSpecularStrength");
    g_uwLoc.uAuxMapMode       = glGetUniformLocation(g_underwaterProg, "uAuxMapMode");
    g_uwLoc.uTexBed2Diffuse   = glGetUniformLocation(g_underwaterProg, "uTexBed2Diffuse");
    g_uwLoc.uTexBed2Normal    = glGetUniformLocation(g_underwaterProg, "uTexBed2Normal");
    g_uwLoc.uTexBed2Rough     = glGetUniformLocation(g_underwaterProg, "uTexBed2Rough");
    g_uwLoc.uHasBed2          = glGetUniformLocation(g_underwaterProg, "uHasBed2");
    g_uwLoc.uHasBed2Normal    = glGetUniformLocation(g_underwaterProg, "uHasBed2Normal");
    g_uwLoc.uHasBed2Rough     = glGetUniformLocation(g_underwaterProg, "uHasBed2Rough");
    g_uwLoc.uBed2Scale        = glGetUniformLocation(g_underwaterProg, "uBed2Scale");
    g_uwLoc.uSwayAmp          = glGetUniformLocation(g_underwaterProg, "uSwayAmp");
    g_uwLoc.uSwayMinY         = glGetUniformLocation(g_underwaterProg, "uSwayMinY");
    g_uwLoc.uSwayHeight       = glGetUniformLocation(g_underwaterProg, "uSwayHeight");

    g_glLoc.uViewInv    = glGetUniformLocation(g_glassProg, "uViewInv");
    g_glLoc.uCameraPos  = glGetUniformLocation(g_glassProg, "uCameraPos");
    g_glLoc.uTime       = glGetUniformLocation(g_glassProg, "uTime");
    g_glLoc.uDayFactor  = glGetUniformLocation(g_glassProg, "uDayFactor");
    g_glLoc.uWaterLevel = glGetUniformLocation(g_glassProg, "uWaterLevel");
    g_glLoc.uSunDir     = glGetUniformLocation(g_glassProg, "uSunDir");
    g_glLoc.uSunColor   = glGetUniformLocation(g_glassProg, "uSunColor");
    g_glLoc.uFogColor   = glGetUniformLocation(g_glassProg, "uFogColor");

    g_shadersReady = true;
    std::cout << "[ShaderPipeline] Initialized GLSL 3.30 compatibility shaders "
                 "(UnderwaterMaterial + TunnelGlass).\n";
    return true;
}

void shutdownShaders() {
    if (g_underwaterProg) {
        glDeleteProgram(g_underwaterProg);
        g_underwaterProg = 0;
    }
    if (g_glassProg) {
        glDeleteProgram(g_glassProg);
        g_glassProg = 0;
    }
    g_shadersReady = false;
}

bool areShadersReady() {
    return g_shadersReady && g_shadersEnabled;
}

bool isShaderRenderingEnabled() {
    return g_shadersEnabled;
}

void setShaderRenderingEnabled(bool enabled) {
    g_shadersEnabled = enabled;
}

bool isUnderwaterShaderActive() {
    return g_underwaterActive;
}

void setShaderFrameParams(const ShaderFrameParams& params) {
    g_frame = params;
}

bool beginUnderwaterShader(bool receiveCaustics,
                           float normalStrength,
                           float defaultRoughness,
                           float causticScale) {
    if (!areShadersReady()) {
        g_underwaterActive = false;
        return false;
    }

    glUseProgram(g_underwaterProg);
    g_underwaterActive = true;
    glUniformMatrix4fv(g_uwLoc.uViewInv, 1, GL_FALSE, g_frame.viewInvMat16);
    glUniform3f(g_uwLoc.uCameraPos, g_frame.camX, g_frame.camY, g_frame.camZ);
    glUniform1f(g_uwLoc.uTime, g_frame.timeSec);
    glUniform1f(g_uwLoc.uDayFactor, g_frame.dayFactor);
    glUniform1f(g_uwLoc.uWaterLevel, g_frame.waterLevel);
    glUniform3fv(g_uwLoc.uFogColor, 1, g_frame.fogColor);
    glUniform3fv(g_uwLoc.uSunDir, 1, g_frame.sunDir);
    glUniform3fv(g_uwLoc.uSunColor, 1, g_frame.sunColor);
    glUniform3fv(g_uwLoc.uSkyAmbient, 1, g_frame.skyAmbient);
    glUniform3fv(g_uwLoc.uGroundAmbient, 1, g_frame.groundAmbient);

    glUniform1i(g_uwLoc.uTexDiffuse, 0);
    glUniform1i(g_uwLoc.uTexNormal, 1);
    glUniform1i(g_uwLoc.uTexARM, 2);
    glUniform1i(g_uwLoc.uTexBed2Diffuse, 3);
    glUniform1i(g_uwLoc.uTexBed2Normal, 4);
    glUniform1i(g_uwLoc.uTexBed2Rough, 5);

    glUniform1i(g_uwLoc.uReceiveCaustics, receiveCaustics ? 1 : 0);
    glUniform1f(g_uwLoc.uNormalStrength, normalStrength);
    glUniform1f(g_uwLoc.uDefaultRoughness, defaultRoughness);
    glUniform1f(g_uwLoc.uCausticScale, causticScale);

    // Safe defaults
    glUniform1i(g_uwLoc.uHasDiffuse, 0);
    glUniform1i(g_uwLoc.uHasNormal, 0);
    glUniform1i(g_uwLoc.uHasARM, 0);
    glUniform1i(g_uwLoc.uAuxMapMode, 1);
    glUniform1i(g_uwLoc.uHasBed2, 0);
    glUniform1i(g_uwLoc.uHasBed2Normal, 0);
    glUniform1i(g_uwLoc.uHasBed2Rough, 0);
    glUniform1f(g_uwLoc.uBed2Scale, 0.08f);
    glUniform1f(g_uwLoc.uSwayAmp, 0.0f);
    glUniform1f(g_uwLoc.uSwayMinY, 0.0f);
    glUniform1f(g_uwLoc.uSwayHeight, 1.0f);
    glUniform3f(g_uwLoc.uTint, 1.0f, 1.0f, 1.0f);
    glUniform4f(g_uwLoc.uBaseDiffuse, 1.0f, 1.0f, 1.0f, 1.0f);
    glUniform1f(g_uwLoc.uSpecularStrength, 0.25f);
    return true;
}

void setUnderwaterMaterialUniforms(bool hasDiffuse,
                                   bool hasNormal,
                                   bool hasARM,
                                   const float tint[3],
                                   const float baseDiffuse[4],
                                   float specularStrength,
                                   float normalStrength,
                                   int auxMapMode) {
    if (!areShadersReady()) return;

    glUniform1i(g_uwLoc.uHasDiffuse, hasDiffuse ? 1 : 0);
    glUniform1i(g_uwLoc.uHasNormal, hasNormal ? 1 : 0);
    glUniform1i(g_uwLoc.uHasARM, hasARM ? 1 : 0);
    glUniform1i(g_uwLoc.uAuxMapMode, auxMapMode);
    glUniform3fv(g_uwLoc.uTint, 1, tint);
    glUniform4fv(g_uwLoc.uBaseDiffuse, 1, baseDiffuse);
    glUniform1f(g_uwLoc.uSpecularStrength, specularStrength);
    if (normalStrength >= 0.0f) {
        glUniform1f(g_uwLoc.uNormalStrength, normalStrength);
    }
}

void setUnderwaterSecondaryBed(bool enabled,
                             bool hasNormal,
                             bool hasRough,
                             float blendScale) {
    if (!areShadersReady()) return;
    glUniform1i(g_uwLoc.uHasBed2, enabled ? 1 : 0);
    glUniform1i(g_uwLoc.uHasBed2Normal, hasNormal ? 1 : 0);
    glUniform1i(g_uwLoc.uHasBed2Rough, hasRough ? 1 : 0);
    glUniform1f(g_uwLoc.uBed2Scale, blendScale);
}

void setUnderwaterSway(float amplitude, float baseWorldY, float worldHeight) {
    if (!areShadersReady()) return;
    glUniform1f(g_uwLoc.uSwayAmp, amplitude);
    glUniform1f(g_uwLoc.uSwayMinY, baseWorldY);
    glUniform1f(g_uwLoc.uSwayHeight, worldHeight);
}

bool beginTunnelGlassShader() {
    if (!areShadersReady()) {
        g_underwaterActive = false;
        return false;
    }

    glUseProgram(g_glassProg);
    g_underwaterActive = false;
    glUniformMatrix4fv(g_glLoc.uViewInv, 1, GL_FALSE, g_frame.viewInvMat16);
    glUniform3f(g_glLoc.uCameraPos, g_frame.camX, g_frame.camY, g_frame.camZ);
    glUniform1f(g_glLoc.uTime, g_frame.timeSec);
    glUniform1f(g_glLoc.uDayFactor, g_frame.dayFactor);
    glUniform1f(g_glLoc.uWaterLevel, g_frame.waterLevel);
    glUniform3fv(g_glLoc.uSunDir, 1, g_frame.sunDir);
    glUniform3fv(g_glLoc.uSunColor, 1, g_frame.sunColor);
    glUniform3fv(g_glLoc.uFogColor, 1, g_frame.fogColor);
    return true;
}

void endShader() {
    g_underwaterActive = false;
    if (!GLAD_GL_VERSION_3_3) return;
    glUseProgram(0);
    for (int unit = 5; unit >= 0; --unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}
