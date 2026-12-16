// Solar System Demo - GLFW + OpenGL 3.3 Core
// A self-contained, texture-free solar system renderer.
//
// Controls:
//   Left drag      : orbit the camera
//   Wheel          : zoom in / out
//   SPACE          : pause / resume simulation
//   + / -          : increase / decrease time scale
//   O              : toggle orbit lines
//   1 / 2 / 3 / 4  : view presets (overview / follow Earth / Sun closeup / top-down)
//   R              : reset camera, time scale and view
//   ESC            : close the window

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Minimal vector / matrix helpers (column-major, OpenGL convention)
// ---------------------------------------------------------------------------
struct Vec3 {
    float x, y, z;
    Vec3(float x_ = 0, float y_ = 0, float z_ = 0) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
    Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
};
static Vec3 cross(const Vec3& a, const Vec3& b) {
    return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 normalize(Vec3 v) {
    float len = std::sqrt(dot(v, v));
    return len > 1e-6f ? v * (1.0f / len) : Vec3();
}

struct Mat4 {
    float m[16];
    explicit Mat4(bool identity = true) {
        for (int i = 0; i < 16; ++i) m[i] = 0.0f;
        if (identity) { m[0] = m[5] = m[10] = m[15] = 1.0f; }
    }
    static Mat4 multiply(const Mat4& a, const Mat4& b) {
        Mat4 r(false);
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row) {
                float s = 0.0f;
                for (int k = 0; k < 4; ++k) s += a.m[k * 4 + row] * b.m[c * 4 + k];
                r.m[c * 4 + row] = s;
            }
        return r;
    }
    static Mat4 perspective(float fovy, float aspect, float nearZ, float farZ) {
        float f = 1.0f / std::tan(fovy * 0.5f);
        Mat4 r(false);
        r.m[0] = f / aspect;
        r.m[5] = f;
        r.m[10] = (farZ + nearZ) / (nearZ - farZ);
        r.m[11] = -1.0f;
        r.m[14] = (2.0f * farZ * nearZ) / (nearZ - farZ);
        return r;
    }
    static Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
        Vec3 f = normalize(center - eye);
        Vec3 s = normalize(cross(f, up));
        Vec3 u = cross(s, f);
        Mat4 r;
        r.m[0] = s.x;  r.m[4] = s.y;  r.m[8]  = s.z;  r.m[12] = -dot(s, eye);
        r.m[1] = u.x;  r.m[5] = u.y;  r.m[9]  = u.z;  r.m[13] = -dot(u, eye);
        r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = dot(f, eye);
        return r;
    }
    static Mat4 translate(const Vec3& t) {
        Mat4 r;
        r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
        return r;
    }
    static Mat4 rotateY(float a) {
        Mat4 r;
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c;  r.m[2] = -s;
        r.m[8] = s;  r.m[10] = c;
        return r;
    }
    static Mat4 rotateX(float a) {
        Mat4 r;
        float c = std::cos(a), s = std::sin(a);
        r.m[5] = c;  r.m[6] = s;
        r.m[9] = -s; r.m[10] = c;
        return r;
    }
    static Mat4 scale(float s) {
        Mat4 r;
        r.m[0] = r.m[5] = r.m[10] = s;
        return r;
    }
};
static Mat4 operator*(const Mat4& a, const Mat4& b) { return Mat4::multiply(a, b); }

// ---------------------------------------------------------------------------
// Geometry: UV sphere, line circle, star field
// ---------------------------------------------------------------------------
struct Mesh { GLuint vao = 0, vbo = 0, ebo = 0; int count = 0; GLenum mode = GL_TRIANGLES; };

// Interleaved vertex: position(3) + normal(3) + uv(2)
static Mesh makeSphere(float radius, int segments, int rings) {
    struct V { float px, py, pz, nx, ny, nz, u, v; };
    std::vector<V> verts;
    std::vector<unsigned int> idx;
    const float PI = 3.14159265f;
    for (int i = 0; i <= rings; ++i) {
        float theta = PI * i / rings;
        for (int j = 0; j <= segments; ++j) {
            float phi = 2.0f * PI * j / segments;
            float nx = std::sin(theta) * std::cos(phi);
            float ny = std::cos(theta);
            float nz = std::sin(theta) * std::sin(phi);
            verts.push_back({nx * radius, ny * radius, nz * radius, nx, ny, nz,
                             (float)j / segments, (float)i / rings});
        }
    }
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < segments; ++j) {
            unsigned int a = i * (segments + 1) + j;
            unsigned int b = a + segments + 1;
            idx.push_back(a); idx.push_back(b); idx.push_back(a + 1);
            idx.push_back(a + 1); idx.push_back(b); idx.push_back(b + 1);
        }
    }
    Mesh g;
    g.count = (int)idx.size();
    glGenVertexArrays(1, &g.vao);
    glGenBuffers(1, &g.vbo);
    glGenBuffers(1, &g.ebo);
    glBindVertexArray(g.vao);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(V), verts.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(unsigned int), idx.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    return g;
}

// Simple colored vertex: position(3) + color(3) + size(1)
struct SVertex { float px, py, pz, r, g, b, size; };
static Mesh makeLineCircle(float radius, int segments, Vec3 color) {
    std::vector<SVertex> verts;
    const float PI = 3.14159265f;
    for (int i = 0; i <= segments; ++i) {
        float a = 2.0f * PI * i / segments;
        verts.push_back({radius * std::cos(a), 0.0f, radius * std::sin(a),
                         color.x, color.y, color.z, 1.0f});
    }
    Mesh g;
    g.count = (int)verts.size();
    g.mode = GL_LINE_STRIP;
    glGenVertexArrays(1, &g.vao);
    glGenBuffers(1, &g.vbo);
    glBindVertexArray(g.vao);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(SVertex), verts.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glBindVertexArray(0);
    return g;
}

static Mesh makeStars(int count, float shellRadius) {
    std::vector<SVertex> verts;
    std::srand(20261209);
    for (int i = 0; i < count; ++i) {
        float u = (float)std::rand() / RAND_MAX * 2.0f - 1.0f;
        float a = (float)std::rand() / RAND_MAX * 6.2831853f;
        float r = std::sqrt(1.0f - u * u);
        Vec3 p(shellRadius * r * std::cos(a), shellRadius * u, shellRadius * r * std::sin(a));
        float b = 0.45f + 0.55f * ((float)std::rand() / RAND_MAX);
        float tint = (float)std::rand() / RAND_MAX;
        Vec3 c = tint < 0.25f ? Vec3(b, b * 0.82f, b * 0.65f)
               : tint > 0.85f ? Vec3(b * 0.75f, b * 0.85f, b)
                              : Vec3(b, b, b);
        float sz = 1.0f + 2.4f * ((float)std::rand() / RAND_MAX);
        verts.push_back({p.x, p.y, p.z, c.x, c.y, c.z, sz});
    }
    Mesh g;
    g.count = (int)verts.size();
    g.mode = GL_POINTS;
    glGenVertexArrays(1, &g.vao);
    glGenBuffers(1, &g.vbo);
    glBindVertexArray(g.vao);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(SVertex), verts.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glBindVertexArray(0);
    return g;
}

// ---------------------------------------------------------------------------
// Shaders
// ---------------------------------------------------------------------------
static const char* NOISE_GLSL = R"(
float hash31(vec3 p) {
    p = fract(p * 0.3183099 + vec3(0.11, 0.17, 0.13));
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
float noise(vec3 x) {
    vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash31(i+vec3(0,0,0)), hash31(i+vec3(1,0,0)), f.x),
                   mix(hash31(i+vec3(0,1,0)), hash31(i+vec3(1,1,0)), f.x), f.y),
               mix(mix(hash31(i+vec3(0,0,1)), hash31(i+vec3(1,0,1)), f.x),
                   mix(hash31(i+vec3(0,1,1)), hash31(i+vec3(1,1,1)), f.x), f.y), f.z);
}
float fbm(vec3 p) {
    float v = 0.0f, a = 0.5f;
    for (int i = 0; i < 5; ++i) { v += a * noise(p); p *= 2.0; a *= 0.5; }
    return v;
}
)";

static const char* SURFACE_VS = R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUv;
uniform mat4 uModel, uView, uProj;
out vec3 vLocal; out vec3 vWorld; out vec3 vNormal; out vec2 vUv;
void main() {
    vLocal = aPos;
    vec4 w = uModel * vec4(aPos, 1.0);
    vWorld = w.xyz;
    vNormal = mat3(uModel) * aNormal;
    vUv = aUv;
    gl_Position = uProj * uView * w;
}
)";

static const std::string SUN_FS = std::string(R"(
#version 330 core
in vec3 vLocal; in vec3 vWorld; in vec3 vNormal; in vec2 vUv;
uniform float uTime; uniform vec3 uEye;
out vec4 FragColor;
)") + NOISE_GLSL + R"(
void main() {
    vec3 p = normalize(vLocal);
    float n1 = fbm(p * 5.0 + vec3(0.0, uTime * 0.12, 0.0));
    float n2 = fbm(p * 11.0 - vec3(uTime * 0.08, 0.0, uTime * 0.05));
    float heat = n1 * 0.68 + n2 * 0.32;
    vec3 base = mix(vec3(0.75, 0.12, 0.02), vec3(1.0, 0.78, 0.18), smoothstep(0.28, 0.72, heat));
    base = mix(base, vec3(1.0, 0.95, 0.62), smoothstep(0.68, 0.9, heat) * 0.5);
    vec3 N = normalize(vNormal), V = normalize(uEye - vWorld);
    float rim = pow(1.0 - max(dot(N, V), 0.0), 2.0);
    vec3 col = base + vec3(1.0, 0.42, 0.08) * rim * 1.1;
    FragColor = vec4(col, 1.0);
}
)";

static const std::string PLANET_FS = std::string(R"(
#version 330 core
in vec3 vLocal; in vec3 vWorld; in vec3 vNormal; in vec2 vUv;
uniform int uType; uniform vec3 uLight; uniform vec3 uEye; uniform float uTime;
out vec4 FragColor;
)") + NOISE_GLSL + R"(
void main() {
    vec3 p = normalize(vLocal);
    vec3 N = normalize(vNormal);
    vec3 L = normalize(uLight - vWorld);
    vec3 V = normalize(uEye - vWorld);
    vec3 H = normalize(L + V);
    vec3 base = vec3(0.5);
    float specStrength = 0.0, atmo = 0.0;
    vec3 atmoColor = vec3(0.3, 0.5, 1.0);

    if (uType == 0) {                       // Earth
        float h = fbm(p * 2.3) + 0.35 * fbm(p * 7.0);
        float land = smoothstep(0.52, 0.58, h);
        vec3 ocean = mix(vec3(0.01, 0.09, 0.32), vec3(0.04, 0.34, 0.58), fbm(p * 4.0));
        vec3 ground = mix(vec3(0.10, 0.38, 0.10), vec3(0.58, 0.46, 0.22), smoothstep(0.55, 0.78, h));
        base = mix(ocean, ground, land);
        base = mix(base, vec3(0.88, 0.93, 0.98), smoothstep(0.80, 0.93, abs(p.y)));
        specStrength = (1.0 - land) * 0.9;
        atmo = 1.0;
    } else if (uType == 1) {                // Moon
        float cr = fbm(p * 9.0);
        base = mix(vec3(0.26), vec3(0.62), smoothstep(0.32, 0.72, cr));
        specStrength = 0.04;
    } else if (uType == 2) {                // Mars
        float h = fbm(p * 3.0);
        base = mix(vec3(0.42, 0.14, 0.07), vec3(0.78, 0.42, 0.22), smoothstep(0.34, 0.72, h));
        base = mix(base, vec3(0.92, 0.88, 0.84), smoothstep(0.86, 0.96, abs(p.y)));
        specStrength = 0.05;
    } else {                                // Venus
        float cl = fbm(p * 4.0 + vec3(uTime * 0.04, 0.0, 0.0));
        base = mix(vec3(0.58, 0.44, 0.20), vec3(0.95, 0.84, 0.58), smoothstep(0.38, 0.72, cl));
        specStrength = 0.12; atmo = 0.6;
        atmoColor = vec3(1.0, 0.82, 0.45);
    }

    float diff = max(dot(N, L), 0.0);
    float ambient = 0.055;
    float spec = pow(max(dot(N, H), 0.0), 56.0) * specStrength;
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0) * atmo * max(diff, 0.25);
    vec3 col = base * (ambient + diff) + vec3(1.0) * spec + atmoColor * rim * 0.55;
    col = pow(col, vec3(1.0 / 2.2));
    FragColor = vec4(col, 1.0);
}
)";

// Additive glow shell around the sun
static const char* GLOW_FS = R"(
#version 330 core
in vec3 vLocal; in vec3 vWorld; in vec3 vNormal; in vec2 vUv;
uniform vec3 uEye; uniform float uPulse;
out vec4 FragColor;
void main() {
    vec3 N = normalize(vNormal), V = normalize(uEye - vWorld);
    float rim = 1.0 - max(dot(N, V), 0.0);
    // Soft halo: bright near the sun, fading smoothly to transparent outward.
    float a = pow(rim, 1.6) * (1.0 - smoothstep(0.72, 1.0, rim)) * 1.15 * uPulse;
    vec3 col = mix(vec3(1.0, 0.32, 0.04), vec3(1.0, 0.75, 0.26), rim);
    FragColor = vec4(col * a, a);
}
)";

static const char* SIMPLE_VS = R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aColor;
layout(location=2) in float aSize;
uniform mat4 uModel, uView, uProj;
out vec3 vColor;
void main() {
    vColor = aColor;
    gl_Position = uProj * uView * uModel * vec4(aPos, 1.0);
    gl_PointSize = aSize;
}
)";
static const char* SIMPLE_FS = R"(
#version 330 core
in vec3 vColor;
uniform bool uRound;
out vec4 FragColor;
void main() {
    float a = 1.0;
    if (uRound) {
        float d = length(gl_PointCoord - vec2(0.5));
        if (d > 0.5) discard;
        a = smoothstep(0.5, 0.1, d);
    }
    FragColor = vec4(vColor, a);
}
)";

static GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char buf[1024];
        glGetShaderInfoLog(s, sizeof(buf), nullptr, buf);
        std::fprintf(stderr, "Shader compile error: %s\n", buf);
        glDeleteShader(s);
        return 0;
    }
    return s;
}
static GLuint createProgram(const char* vs, const char* fs) {
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glBindAttribLocation(p, 0, "aPos");
    glBindAttribLocation(p, 1, "aNormal");
    glBindAttribLocation(p, 2, "aUv");
    glLinkProgram(p);
    int ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char buf[1024];
        glGetProgramInfoLog(p, sizeof(buf), nullptr, buf);
        std::fprintf(stderr, "Program link error: %s\n", buf);
        return 0;
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

// ---------------------------------------------------------------------------
// Simulation state
// ---------------------------------------------------------------------------
static float gYaw = 0.65f, gPitch = 0.28f, gDist = 15.0f;
static bool gDrag = false;
static double gLastX = 0.0, gLastY = 0.0;
static float gSimTime = 0.0f;
static float gTimeScale = 1.0f;
static bool gPaused = false;
static bool gShowOrbits = true;
static int gViewMode = 0;   // 0 overview, 1 follow Earth, 2 Sun closeup, 3 top-down

static void resetView() {
    gYaw = 0.65f; gPitch = 0.28f; gDist = 15.0f;
    gTimeScale = 1.0f; gPaused = false; gShowOrbits = true; gViewMode = 0;
}

static void cursorCallback(GLFWwindow* w, double x, double y) {
    if (gDrag) {
        gYaw += (float)(x - gLastX) * 0.006f;
        gPitch -= (float)(y - gLastY) * 0.006f;
        gPitch = std::max(-1.45f, std::min(1.45f, gPitch));
    }
    gLastX = x; gLastY = y;
}
static void mouseCallback(GLFWwindow* w, int button, int action, int mods) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        gDrag = (action == GLFW_PRESS);
        glfwGetCursorPos(w, &gLastX, &gLastY);
    }
}
static void scrollCallback(GLFWwindow* w, double x, double y) {
    gDist -= (float)y * 0.9f;
    gDist = std::max(2.0f, std::min(45.0f, gDist));
}
static void keyCallback(GLFWwindow* w, int key, int scancode, int action, int mods) {
    if (action != GLFW_PRESS) return;
    switch (key) {
    case GLFW_KEY_ESCAPE:
        glfwSetWindowShouldClose(w, GLFW_TRUE); break;
    case GLFW_KEY_SPACE:
        gPaused = !gPaused; break;
    case GLFW_KEY_EQUAL:
    case GLFW_KEY_KP_ADD:
        gTimeScale = std::min(12.0f, gTimeScale * 1.4f); break;
    case GLFW_KEY_MINUS:
    case GLFW_KEY_KP_SUBTRACT:
        gTimeScale = std::max(0.1f, gTimeScale / 1.4f); break;
    case GLFW_KEY_O:
        gShowOrbits = !gShowOrbits; break;
    case GLFW_KEY_1:
        gViewMode = 0; gDist = 15.0f; gPitch = 0.28f; break;
    case GLFW_KEY_2:
        gViewMode = 1; gDist = 3.0f; gPitch = 0.12f; break;
    case GLFW_KEY_3:
        gViewMode = 2; gDist = 3.4f; gPitch = 0.10f; break;
    case GLFW_KEY_4:
        gViewMode = 3; gDist = 24.0f; gPitch = 1.42f; break;
    case GLFW_KEY_R:
        resetView(); break;
    default:
        break;
    }
}

int main() {
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW\n");
        return -1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    GLFWwindow* window = glfwCreateWindow(1280, 800, "Solar System - OpenGL 3.3", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Failed to create GLFW window\n");
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to initialize GLAD\n");
        return -1;
    }
    glfwSetCursorPosCallback(window, cursorCallback);
    glfwSetMouseButtonCallback(window, mouseCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetKeyCallback(window, keyCallback);

    GLuint sunProg = createProgram(SURFACE_VS, SUN_FS.c_str());
    GLuint planetProg = createProgram(SURFACE_VS, PLANET_FS.c_str());
    GLuint glowProg = createProgram(SURFACE_VS, GLOW_FS);
    GLuint simpleProg = createProgram(SIMPLE_VS, SIMPLE_FS);
    if (!sunProg || !planetProg || !glowProg || !simpleProg) return -1;

    // Orbital radii and body sizes
    const float EARTH_ORBIT = 7.0f;
    const float VENUS_ORBIT = 4.4f;
    const float MARS_ORBIT = 10.2f;
    const float MOON_ORBIT = 1.05f;

    Mesh sphereHi = makeSphere(1.0f, 64, 40);
    Mesh sphereMid = makeSphere(1.0f, 40, 26);
    Mesh sphereLow = makeSphere(1.0f, 24, 16);
    Mesh glowSphere = makeSphere(1.0f, 48, 32);
    Mesh earthOrbit = makeLineCircle(EARTH_ORBIT, 200, Vec3(0.22f, 0.32f, 0.5f));
    Mesh venusOrbit = makeLineCircle(VENUS_ORBIT, 200, Vec3(0.34f, 0.28f, 0.19f));
    Mesh marsOrbit = makeLineCircle(MARS_ORBIT, 200, Vec3(0.38f, 0.22f, 0.18f));
    Mesh moonOrbit = makeLineCircle(MOON_ORBIT, 96, Vec3(0.5f, 0.5f, 0.5f));
    Mesh stars = makeStars(1400, 90.0f);

    // Uniform locations
    GLint suModel = glGetUniformLocation(sunProg, "uModel");
    GLint suView = glGetUniformLocation(sunProg, "uView");
    GLint suProj = glGetUniformLocation(sunProg, "uProj");
    GLint suTime = glGetUniformLocation(sunProg, "uTime");
    GLint suEye = glGetUniformLocation(sunProg, "uEye");
    GLint puModel = glGetUniformLocation(planetProg, "uModel");
    GLint puView = glGetUniformLocation(planetProg, "uView");
    GLint puProj = glGetUniformLocation(planetProg, "uProj");
    GLint puType = glGetUniformLocation(planetProg, "uType");
    GLint puLight = glGetUniformLocation(planetProg, "uLight");
    GLint puEye = glGetUniformLocation(planetProg, "uEye");
    GLint puTime = glGetUniformLocation(planetProg, "uTime");
    GLint guModel = glGetUniformLocation(glowProg, "uModel");
    GLint guView = glGetUniformLocation(glowProg, "uView");
    GLint guProj = glGetUniformLocation(glowProg, "uProj");
    GLint guEye = glGetUniformLocation(glowProg, "uEye");
    GLint guPulse = glGetUniformLocation(glowProg, "uPulse");
    GLint luModel = glGetUniformLocation(simpleProg, "uModel");
    GLint luView = glGetUniformLocation(simpleProg, "uView");
    GLint luProj = glGetUniformLocation(simpleProg, "uProj");
    GLint luRound = glGetUniformLocation(simpleProg, "uRound");

    std::printf("Controls: drag=orbit | wheel=zoom | SPACE=pause | +/-=speed | O=orbits\n");
    std::printf("         1=overview 2=follow Earth 3=Sun closeup 4=top-down | R=reset | ESC=quit\n");

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    double lastTime = glfwGetTime();
    double titleTimer = 0.0;

    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();
        float dt = (float)(now - lastTime);
        lastTime = now;
        if (!gPaused) gSimTime += dt * gTimeScale;

        float t = gSimTime;
        // Orbital angles (radians per simulation second)
        float venusA = t * 0.55f;
        float earthA = t * 0.35f;
        float marsA = t * 0.22f;
        float moonA = t * 1.7f;
        Vec3 sunPos(0, 0, 0);
        Vec3 earthPos(EARTH_ORBIT * std::cos(earthA), 0, EARTH_ORBIT * std::sin(earthA));
        Vec3 venusPos(VENUS_ORBIT * std::cos(venusA), 0, VENUS_ORBIT * std::sin(venusA));
        Vec3 marsPos(MARS_ORBIT * std::cos(marsA), 0, MARS_ORBIT * std::sin(marsA));
        Vec3 moonPos = earthPos + Vec3(MOON_ORBIT * std::cos(moonA), 0, MOON_ORBIT * std::sin(moonA));

        // Camera (target depends on view mode)
        Vec3 target(0, 0, 0);
        if (gViewMode == 1) target = earthPos;
        Vec3 eye(target.x + gDist * std::cos(gPitch) * std::sin(gYaw),
                 target.y + gDist * std::sin(gPitch),
                 target.z + gDist * std::cos(gPitch) * std::cos(gYaw));
        Mat4 view = Mat4::lookAt(eye, target, Vec3(0, 1, 0));
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        glViewport(0, 0, fbW, fbH);
        Mat4 proj = Mat4::perspective(45.0f * 3.14159265f / 180.0f, (float)fbW / fbH, 0.05f, 300.0f);

        glClearColor(0.012f, 0.015f, 0.028f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // --- Star field (drawn first, depth write off) ---
        Mat4 identity;
        glDepthMask(GL_FALSE);
        glUseProgram(simpleProg);
        glUniformMatrix4fv(luModel, 1, GL_FALSE, &identity.m[0]);
        glUniformMatrix4fv(luView, 1, GL_FALSE, &view.m[0]);
        glUniformMatrix4fv(luProj, 1, GL_FALSE, &proj.m[0]);
        glUniform1i(luRound, GL_TRUE);
        glBindVertexArray(stars.vao);
        glDrawArrays(stars.mode, 0, stars.count);
        glBindVertexArray(0);
        glDepthMask(GL_TRUE);

        // --- Orbit lines ---
        if (gShowOrbits) {
            glUseProgram(simpleProg);
            glUniformMatrix4fv(luView, 1, GL_FALSE, &view.m[0]);
            glUniformMatrix4fv(luProj, 1, GL_FALSE, &proj.m[0]);
            glUniform1i(luRound, GL_FALSE);
            glUniformMatrix4fv(luModel, 1, GL_FALSE, &identity.m[0]);
            glBindVertexArray(venusOrbit.vao); glDrawArrays(venusOrbit.mode, 0, venusOrbit.count);
            glBindVertexArray(earthOrbit.vao); glDrawArrays(earthOrbit.mode, 0, earthOrbit.count);
            glBindVertexArray(marsOrbit.vao);  glDrawArrays(marsOrbit.mode, 0, marsOrbit.count);
            // Moon orbit follows Earth
            Mat4 moonOrbitModel = Mat4::translate(earthPos);
            glUniformMatrix4fv(luModel, 1, GL_FALSE, &moonOrbitModel.m[0]);
            glBindVertexArray(moonOrbit.vao); glDrawArrays(moonOrbit.mode, 0, moonOrbit.count);
            glUniformMatrix4fv(luModel, 1, GL_FALSE, &identity.m[0]);
            glBindVertexArray(0);
        }

        // --- Sun (self-lit) ---
        Mat4 sunModel = Mat4::rotateY(t * 0.12f) * Mat4::scale(1.25f);
        glUseProgram(sunProg);
        glUniformMatrix4fv(suModel, 1, GL_FALSE, &sunModel.m[0]);
        glUniformMatrix4fv(suView, 1, GL_FALSE, &view.m[0]);
        glUniformMatrix4fv(suProj, 1, GL_FALSE, &proj.m[0]);
        glUniform1f(suTime, t);
        glUniform3f(suEye, eye.x, eye.y, eye.z);
        glBindVertexArray(sphereHi.vao);
        glDrawElements(GL_TRIANGLES, sphereHi.count, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);

        // --- Sun glow (additive, no depth write) ---
        Mat4 glowModel = Mat4::rotateY(t * 0.12f) * Mat4::scale(1.25f * 1.42f);
        glDepthMask(GL_FALSE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glUseProgram(glowProg);
        glUniformMatrix4fv(guModel, 1, GL_FALSE, &glowModel.m[0]);
        glUniformMatrix4fv(guView, 1, GL_FALSE, &view.m[0]);
        glUniformMatrix4fv(guProj, 1, GL_FALSE, &proj.m[0]);
        glUniform3f(guEye, eye.x, eye.y, eye.z);
        glUniform1f(guPulse, 0.85f + 0.15f * std::sin((float)now * 1.5f));
        glBindVertexArray(glowSphere.vao);
        glDrawElements(GL_TRIANGLES, glowSphere.count, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
        glDepthMask(GL_TRUE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // --- Planets ---
        glUseProgram(planetProg);
        glUniformMatrix4fv(puView, 1, GL_FALSE, &view.m[0]);
        glUniformMatrix4fv(puProj, 1, GL_FALSE, &proj.m[0]);
        glUniform3f(puLight, sunPos.x, sunPos.y, sunPos.z);
        glUniform3f(puEye, eye.x, eye.y, eye.z);
        glUniform1f(puTime, t);

        auto drawPlanet = [&](const Vec3& pos, float radius, float spin, int type, Mesh& mesh) {
            Mat4 model = Mat4::translate(pos) * Mat4::rotateY(spin) * Mat4::scale(radius);
            glUniformMatrix4fv(puModel, 1, GL_FALSE, &model.m[0]);
            glUniform1i(puType, type);
            glBindVertexArray(mesh.vao);
            glDrawElements(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, 0);
            glBindVertexArray(0);
        };
        drawPlanet(venusPos, 0.42f, t * 0.28f, 3, sphereMid);   // Venus
        drawPlanet(earthPos, 0.55f, t * 1.60f, 0, sphereHi);    // Earth
        drawPlanet(moonPos, 0.16f, t * 1.10f, 1, sphereLow);    // Moon
        drawPlanet(marsPos, 0.34f, t * 0.95f, 2, sphereMid);    // Mars

        glfwSwapBuffers(window);
        glfwPollEvents();

        // Update window title once per second with status
        titleTimer += dt;
        if (titleTimer > 1.0) {
            titleTimer = 0.0;
            const char* modeNames[] = {"Overview", "Follow Earth", "Sun Closeup", "Top-Down"};
            char title[160];
            std::snprintf(title, sizeof(title),
                          "Solar System | %s | Speed %.1fx | %s | Drag=orbit Wheel=zoom",
                          modeNames[gViewMode], gTimeScale, gPaused ? "PAUSED" : "RUNNING");
            glfwSetWindowTitle(window, title);
        }
    }

    glDeleteVertexArrays(1, &sphereHi.vao); glDeleteBuffers(1, &sphereHi.vbo); glDeleteBuffers(1, &sphereHi.ebo);
    glDeleteVertexArrays(1, &sphereMid.vao); glDeleteBuffers(1, &sphereMid.vbo); glDeleteBuffers(1, &sphereMid.ebo);
    glDeleteVertexArrays(1, &sphereLow.vao); glDeleteBuffers(1, &sphereLow.vbo); glDeleteBuffers(1, &sphereLow.ebo);
    glDeleteVertexArrays(1, &glowSphere.vao); glDeleteBuffers(1, &glowSphere.vbo); glDeleteBuffers(1, &glowSphere.ebo);
    glDeleteProgram(sunProg); glDeleteProgram(planetProg); glDeleteProgram(glowProg); glDeleteProgram(simpleProg);
    glfwTerminate();
    return 0;
}
