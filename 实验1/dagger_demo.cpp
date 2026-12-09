// Interactive 3D dagger - GLFW + OpenGL 3.3 Core
//
// Controls:
//   Left mouse drag : orbit the camera
//   Mouse wheel     : zoom in / out
//   SPACE           : toggle auto rotation
//   E               : explode / reassemble the dagger
//   R               : reset view
//   ESC             : close the window

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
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
    return Vec3(a.y * b.z - a.z * b.y,
                a.z * b.x - a.x * b.z,
                a.x * b.y - a.y * b.x);
}
static float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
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
};

// ---------------------------------------------------------------------------
// Geometry: flat-shaded triangles (each triangle stores its own face normal)
// ---------------------------------------------------------------------------
struct Geometry {
    std::vector<Vec3> pos;
    std::vector<Vec3> norm;
};

static void addTri(Geometry& g, const Vec3& a, const Vec3& b, const Vec3& c) {
    Vec3 n = normalize(cross(b - a, c - a));
    g.pos.push_back(a); g.norm.push_back(n);
    g.pos.push_back(b); g.norm.push_back(n);
    g.pos.push_back(c); g.norm.push_back(n);
}
static void addQuad(Geometry& g, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
    addTri(g, a, b, c);
    addTri(g, a, c, d);
}

static Geometry makeBox(const Vec3& center, float sx, float sy, float sz) {
    float x = sx * 0.5f, y = sy * 0.5f, z = sz * 0.5f;
    Vec3 v[8] = {
        Vec3(center.x - x, center.y - y, center.z - z),
        Vec3(center.x + x, center.y - y, center.z - z),
        Vec3(center.x + x, center.y + y, center.z - z),
        Vec3(center.x - x, center.y + y, center.z - z),
        Vec3(center.x - x, center.y - y, center.z + z),
        Vec3(center.x + x, center.y - y, center.z + z),
        Vec3(center.x + x, center.y + y, center.z + z),
        Vec3(center.x - x, center.y + y, center.z + z),
    };
    Geometry g;
    addQuad(g, v[4], v[5], v[6], v[7]); // +Z
    addQuad(g, v[1], v[0], v[3], v[2]); // -Z
    addQuad(g, v[5], v[1], v[2], v[6]); // +X
    addQuad(g, v[0], v[4], v[7], v[3]); // -X
    addQuad(g, v[3], v[7], v[6], v[2]); // +Y
    addQuad(g, v[4], v[0], v[1], v[5]); // -Y
    return g;
}

static Geometry makeCylinder(float radius, float y0, float y1, int segments) {
    Geometry g;
    const float PI = 3.14159265f;
    auto P = [&](float a, float y) { return Vec3(radius * std::cos(a), y, radius * std::sin(a)); };
    for (int i = 0; i < segments; ++i) {
        float a0 = 2.0f * PI * i / segments;
        float a1 = 2.0f * PI * (i + 1) / segments;
        Vec3 p0 = P(a0, y0), p1 = P(a1, y0), p2 = P(a1, y1), p3 = P(a0, y1);
        addTri(g, p0, p2, p1);                 // side
        addTri(g, p0, p3, p2);                 // side
        addTri(g, Vec3(0, y1, 0), p2, p3);     // top cap
        addTri(g, Vec3(0, y0, 0), p0, p1);     // bottom cap
    }
    return g;
}

static Geometry makeSphere(float radius, const Vec3& center, int segments, int rings) {
    Geometry g;
    const float PI = 3.14159265f;
    auto P = [&](float theta, float phi) {
        return Vec3(center.x + radius * std::sin(theta) * std::cos(phi),
                    center.y + radius * std::cos(theta),
                    center.z + radius * std::sin(theta) * std::sin(phi));
    };
    for (int i = 0; i < rings; ++i) {
        float t0 = PI * i / rings, t1 = PI * (i + 1) / rings;
        for (int j = 0; j < segments; ++j) {
            float p0 = 2.0f * PI * j / segments, p1 = 2.0f * PI * (j + 1) / segments;
            Vec3 a = P(t0, p0), b = P(t0, p1), c = P(t1, p1), d = P(t1, p0);
            addTri(g, a, b, c);
            addTri(g, a, c, d);
        }
    }
    return g;
}

// Diamond cross-section blade with a central ridge and a tapered tip.
static Geometry makeBlade(float halfWidth, float halfThick, float length, float yBase, int steps) {
    Geometry g;
    auto ring = [&](float h, Vec3 out[4]) {
        float w = halfWidth * (1.0f - h);
        float t = halfThick * (1.0f - h);
        float y = yBase + length * h;
        out[0] = Vec3(-w, y, 0.0f);   // left edge
        out[1] = Vec3(0.0f, y, -t);   // front ridge
        out[2] = Vec3(w, y, 0.0f);    // right edge
        out[3] = Vec3(0.0f, y, t);    // back ridge
    };

    Vec3 base[4], prev[4], cur[4];
    ring(0.0f, base);
    for (int k = 0; k < 4; ++k) prev[k] = base[k];

    for (int i = 1; i <= steps - 1; ++i) {
        ring(float(i) / steps, cur);
        for (int k = 0; k < 4; ++k) {
            int n = (k + 1) % 4;
            addTri(g, prev[k], cur[n], prev[n]);
            addTri(g, prev[k], cur[k], cur[n]);
        }
        for (int k = 0; k < 4; ++k) prev[k] = cur[k];
    }

    Vec3 tip(0.0f, yBase + length, 0.0f);
    for (int k = 0; k < 4; ++k) {
        int n = (k + 1) % 4;
        addTri(g, prev[k], tip, prev[n]);
    }

    addTri(g, base[0], base[1], base[2]); // bottom cap
    addTri(g, base[0], base[2], base[3]);
    return g;
}

// ---------------------------------------------------------------------------
// Shaders
// ---------------------------------------------------------------------------
static const char* VERTEX_SHADER = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;
out vec3 vNormal;
out vec3 vWorld;
void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorld = world.xyz;
    vNormal = mat3(uModel) * aNormal;
    gl_Position = uProj * uView * world;
}
)";

static const char* FRAGMENT_SHADER = R"(
#version 330 core
in vec3 vNormal;
in vec3 vWorld;
uniform vec3 uColor;
uniform vec3 uLight;
uniform vec3 uEye;
uniform float uShininess;
out vec4 FragColor;
void main() {
    vec3 N = normalize(vNormal);
    vec3 L = normalize(uLight - vWorld);
    vec3 V = normalize(uEye - vWorld);
    vec3 H = normalize(L + V);
    float diff = max(dot(N, L), 0.0);
    float spec = pow(max(dot(N, H), 0.0), uShininess);
    float rim  = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    vec3 col = uColor * 0.22
             + uColor * diff * 0.85
             + vec3(1.0) * spec * 0.55
             + uColor * rim * 0.18;
    col = pow(col, vec3(1.0 / 2.2));
    FragColor = vec4(col, 1.0);
}
)";

static GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader compile error: %s\n", log);
    }
    return s;
}

static GLuint createProgram(const char* vs, const char* fs) {
    GLuint p = glCreateProgram();
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    int ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader link error: %s\n", log);
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

// ---------------------------------------------------------------------------
// Dagger parts and interaction state
// ---------------------------------------------------------------------------
struct Part {
    Geometry geo;
    Vec3 color;
    float shininess;
    Vec3 axis;            // direction of the explode animation
    GLuint vao = 0, vbo = 0;
    int count = 0;
};

static void uploadPart(Part& p) {
    int n = static_cast<int>(p.geo.pos.size());
    std::vector<float> data(n * 6);
    for (int i = 0; i < n; ++i) {
        data[i * 6 + 0] = p.geo.pos[i].x;
        data[i * 6 + 1] = p.geo.pos[i].y;
        data[i * 6 + 2] = p.geo.pos[i].z;
        data[i * 6 + 3] = p.geo.norm[i].x;
        data[i * 6 + 4] = p.geo.norm[i].y;
        data[i * 6 + 5] = p.geo.norm[i].z;
    }
    glGenVertexArrays(1, &p.vao);
    glBindVertexArray(p.vao);
    glGenBuffers(1, &p.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
    glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), data.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    p.count = n;
}

static float gYaw = 0.6f, gPitch = 0.18f, gDist = 5.2f;
static bool gDrag = false, gAuto = true;
static double gLastX = 0.0, gLastY = 0.0;
static float gExplode = 0.0f, gExplodeTarget = 0.0f;

static void cursorCallback(GLFWwindow* w, double x, double y) {
    if (gDrag) {
        gYaw += static_cast<float>(x - gLastX) * 0.008f;
        gPitch -= static_cast<float>(y - gLastY) * 0.008f;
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
    gDist -= static_cast<float>(y) * 0.35f;
    gDist = std::max(2.6f, std::min(12.0f, gDist));
}

static void keyCallback(GLFWwindow* w, int key, int scancode, int action, int mods) {
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_ESCAPE) {
        glfwSetWindowShouldClose(w, GLFW_TRUE);
    } else if (key == GLFW_KEY_SPACE) {
        gAuto = !gAuto;
    } else if (key == GLFW_KEY_E) {
        gExplodeTarget = gExplodeTarget > 0.5f ? 0.0f : 1.0f;
    } else if (key == GLFW_KEY_R) {
        gYaw = 0.6f; gPitch = 0.18f; gDist = 5.2f; gExplodeTarget = 0.0f;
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

    GLFWwindow* window = glfwCreateWindow(960, 720, "Interactive 3D Dagger - OpenGL 3.3", nullptr, nullptr);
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

    GLuint program = createProgram(VERTEX_SHADER, FRAGMENT_SHADER);
    GLint uModel = glGetUniformLocation(program, "uModel");
    GLint uView = glGetUniformLocation(program, "uView");
    GLint uProj = glGetUniformLocation(program, "uProj");
    GLint uColor = glGetUniformLocation(program, "uColor");
    GLint uLight = glGetUniformLocation(program, "uLight");
    GLint uEye = glGetUniformLocation(program, "uEye");
    GLint uShininess = glGetUniformLocation(program, "uShininess");

    std::vector<Part> parts;
    {
        Part p;
        p.geo = makeSphere(0.20f, Vec3(0, -1.15f, 0), 24, 16);
        p.color = Vec3(0.86f, 0.64f, 0.22f); p.shininess = 64.0f;
        p.axis = Vec3(0, -0.75f, 0); uploadPart(p); parts.push_back(p);
    }
    {
        Part p;
        p.geo = makeCylinder(0.115f, -1.00f, -0.32f, 24);
        p.color = Vec3(0.30f, 0.17f, 0.09f); p.shininess = 18.0f;
        p.axis = Vec3(0, -0.25f, 0); uploadPart(p); parts.push_back(p);
    }
    {
        Part p;
        p.geo = makeBox(Vec3(0, -0.26f, 0), 1.25f, 0.13f, 0.22f);
        p.color = Vec3(0.86f, 0.64f, 0.22f); p.shininess = 64.0f;
        p.axis = Vec3(0, 0, 0); uploadPart(p); parts.push_back(p);
    }
    {
        Part p;
        p.geo = makeBlade(0.23f, 0.055f, 1.75f, -0.19f, 24);
        p.color = Vec3(0.72f, 0.76f, 0.86f); p.shininess = 96.0f;
        p.axis = Vec3(0, 0.62f, 0); uploadPart(p); parts.push_back(p);
    }

    std::printf("Controls: drag = orbit | wheel = zoom | SPACE = auto-rotate | E = explode | R = reset | ESC = quit\n");

    glEnable(GL_DEPTH_TEST);
    double lastTime = glfwGetTime();

    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();
        float dt = static_cast<float>(now - lastTime);
        lastTime = now;

        if (gAuto) gYaw += dt * 0.35f;
        gExplode += (gExplodeTarget - gExplode) * std::min(1.0f, dt * 5.0f);

        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        glViewport(0, 0, fbW, fbH);
        glClearColor(0.035f, 0.045f, 0.065f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        Vec3 eye(gDist * std::cos(gPitch) * std::sin(gYaw),
                 gDist * std::sin(gPitch),
                 gDist * std::cos(gPitch) * std::cos(gYaw));
        Mat4 view = Mat4::lookAt(eye, Vec3(0, 0.08f, 0), Vec3(0, 1, 0));
        Mat4 proj = Mat4::perspective(45.0f * 3.14159265f / 180.0f,
                                      float(fbW) / float(fbH), 0.1f, 100.0f);
        Vec3 light(3.0f * std::cos(now * 0.6), 4.0f, 3.0f * std::sin(now * 0.6));

        glUseProgram(program);
        glUniformMatrix4fv(uView, 1, GL_FALSE, &view.m[0]);
        glUniformMatrix4fv(uProj, 1, GL_FALSE, &proj.m[0]);
        glUniform3f(uLight, light.x, light.y, light.z);
        glUniform3f(uEye, eye.x, eye.y, eye.z);

        for (const Part& p : parts) {
            Mat4 model = Mat4::translate(p.axis * gExplode);
            glUniformMatrix4fv(uModel, 1, GL_FALSE, &model.m[0]);
            glUniform3f(uColor, p.color.x, p.color.y, p.color.z);
            glUniform1f(uShininess, p.shininess);
            glBindVertexArray(p.vao);
            glDrawArrays(GL_TRIANGLES, 0, p.count);
        }
        glBindVertexArray(0);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    for (Part& p : parts) {
        glDeleteVertexArrays(1, &p.vao);
        glDeleteBuffers(1, &p.vbo);
    }
    glDeleteProgram(program);
    glfwTerminate();
    return 0;
}
