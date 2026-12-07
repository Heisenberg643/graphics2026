#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#endif

#include <GLFW/glfw3.h>
#include <math.h>
#include <stdio.h>

#define PI_F 3.14159265358979323846f

/* ------------------------------------------------------------------------- */
/* 全局状态与交互参数                                                        */
/* ------------------------------------------------------------------------- */
static GLFWwindow *g_window = NULL;

static float  g_rotX = 22.0f;       /* 绕 X 轴俯仰角（度） */
static float  g_rotY = -32.0f;      /* 绕 Y 轴偏航角（度） */
static float  g_distance = 4.2f;    /* 相机观察距离 */
static int    g_dragging = 0;       /* 鼠标左键拖拽标志 */
static double g_lastX = 0.0;
static double g_lastY = 0.0;
static int    g_showWireframe = 0;  /* W 键切换线框网格叠加 */
static int    g_autoRotate = 0;     /* Space 键切换自动旋转 */
static double g_lastTime = 0.0;

typedef struct {
    GLfloat x, y, z;
} Vec3;

typedef struct {
    Vec3 pos;
    Vec3 color;
} Vertex;

/* ------------------------------------------------------------------------- */
/* 彩色菱形八面体晶体几何定义（6 顶点，8 三角面）                            */
/* 上下顶点纵向拉长，赤道四点对称分布，构成切面分明的宝石晶体造型            */
/* ------------------------------------------------------------------------- */
static const Vertex kVertices[6] = {
    {{ 0.00f,  1.32f,  0.00f}, {0.98f, 0.28f, 0.44f}}, /* 0: 顶部（珊瑚品红） */
    {{ 0.00f, -1.32f,  0.00f}, {0.26f, 0.28f, 0.96f}}, /* 1: 底部（深宝石蓝） */
    {{ 0.92f,  0.00f,  0.00f}, {1.00f, 0.78f, 0.22f}}, /* 2: 右侧（暖琥珀金） */
    {{ 0.00f,  0.00f,  0.92f}, {0.14f, 0.88f, 0.64f}}, /* 3: 前侧（翡翠青绿） */
    {{-0.92f,  0.00f,  0.00f}, {0.16f, 0.72f, 0.98f}}, /* 4: 左侧（冰川天蓝） */
    {{ 0.00f,  0.00f, -0.92f}, {0.76f, 0.36f, 0.98f}}, /* 5: 后侧（霓虹紫罗兰） */
};

/* 8 个三角面片（均按外侧逆时针顺序排列） */
static const int kFaces[8][3] = {
    /* 上半晶体 4 面 */
    {0, 3, 2},
    {0, 2, 5},
    {0, 5, 4},
    {0, 4, 3},
    /* 下半晶体 4 面 */
    {1, 2, 3},
    {1, 5, 2},
    {1, 4, 5},
    {1, 3, 4},
};

/* ------------------------------------------------------------------------- */
/* 向量与透视投影工具函数（无 GLU 依赖）                                     */
/* ------------------------------------------------------------------------- */
static Vec3 vec3Sub(Vec3 a, Vec3 b)
{
    Vec3 r = {a.x - b.x, a.y - b.y, a.z - b.z};
    return r;
}

static Vec3 vec3Cross(Vec3 a, Vec3 b)
{
    Vec3 r = {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
    return r;
}

static float vec3Dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static void vec3Normalize(Vec3 *v)
{
    float len = sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
    if (len > 1e-6f) {
        v->x /= len;
        v->y /= len;
        v->z /= len;
    }
}

static void myPerspective(double fovYDeg, double aspect, double zNear, double zFar)
{
    double top = zNear * tan(fovYDeg * 0.5 * (double)PI_F / 180.0);
    double right = top * aspect;
    glFrustum(-right, right, -top, top, zNear, zFar);
}

/* ------------------------------------------------------------------------- */
/* 晶体绘制函数                                                              */
/* ------------------------------------------------------------------------- */
static void drawCrystalFaces(int useVertexColor)
{
    for (int f = 0; f < 8; ++f) {
        const Vertex *a = &kVertices[kFaces[f][0]];
        const Vertex *b = &kVertices[kFaces[f][1]];
        const Vertex *c = &kVertices[kFaces[f][2]];

        /* 计算平面单位外法线，确保切面棱角在光照下清晰可辨 */
        Vec3 n = vec3Cross(vec3Sub(b->pos, a->pos), vec3Sub(c->pos, a->pos));
        Vec3 center = {
            (a->pos.x + b->pos.x + c->pos.x) / 3.0f,
            (a->pos.y + b->pos.y + c->pos.y) / 3.0f,
            (a->pos.z + b->pos.z + c->pos.z) / 3.0f
        };
        if (vec3Dot(n, center) < 0.0f) {
            n.x = -n.x;
            n.y = -n.y;
            n.z = -n.z;
        }
        vec3Normalize(&n);

        glBegin(GL_TRIANGLES);
        glNormal3f(n.x, n.y, n.z);

        if (useVertexColor) glColor3f(a->color.x, a->color.y, a->color.z);
        glVertex3f(a->pos.x, a->pos.y, a->pos.z);

        if (useVertexColor) glColor3f(b->color.x, b->color.y, b->color.z);
        glVertex3f(b->pos.x, b->pos.y, b->pos.z);

        if (useVertexColor) glColor3f(c->color.x, c->color.y, c->color.z);
        glVertex3f(c->pos.x, c->pos.y, c->pos.z);
        glEnd();
    }
}

/* ------------------------------------------------------------------------- */
/* 鼠标与键盘交互回调                                                        */
/* ------------------------------------------------------------------------- */
static void myMouseButtonCallback(GLFWwindow *window, int button, int action, int mods)
{
    (void)mods;
    if (button != GLFW_MOUSE_BUTTON_LEFT) {
        return;
    }

    if (action == GLFW_PRESS) {
        g_dragging = 1;
        glfwGetCursorPos(window, &g_lastX, &g_lastY);
    } else if (action == GLFW_RELEASE) {
        g_dragging = 0;
    }
}

static void myCursorPosCallback(GLFWwindow *window, double xpos, double ypos)
{
    (void)window;
    if (!g_dragging) {
        return;
    }

    float dx = (float)(xpos - g_lastX);
    float dy = (float)(ypos - g_lastY);
    g_lastX = xpos;
    g_lastY = ypos;

    g_rotY += dx * 0.45f;
    g_rotX += dy * 0.45f;

    if (g_rotX > 89.0f) g_rotX = 89.0f;
    if (g_rotX < -89.0f) g_rotX = -89.0f;
}

static void myScrollCallback(GLFWwindow *window, double xoffset, double yoffset)
{
    (void)window;
    (void)xoffset;

    g_distance -= (float)yoffset * 0.3f;
    if (g_distance < 2.4f) g_distance = 2.4f;
    if (g_distance > 8.0f) g_distance = 8.0f;
}

static void myKeyCallback(GLFWwindow *window, int key, int scancode, int action, int mods)
{
    (void)scancode;
    (void)mods;
    if (action != GLFW_PRESS) {
        return;
    }

    switch (key) {
    case GLFW_KEY_W:
        g_showWireframe = !g_showWireframe;
        break;
    case GLFW_KEY_SPACE:
        g_autoRotate = !g_autoRotate;
        break;
    case GLFW_KEY_R:
        g_rotX = 22.0f;
        g_rotY = -32.0f;
        g_distance = 4.2f;
        g_showWireframe = 0;
        g_autoRotate = 0;
        break;
    case GLFW_KEY_ESCAPE:
        glfwSetWindowShouldClose(window, GLFW_TRUE);
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------------- */
/* 生命周期封装：myInit / myDisplay / myClose                                */
/* ------------------------------------------------------------------------- */
static int myInit(void)
{
    if (!glfwInit()) {
        fprintf(stderr, "Error: failed to initialize GLFW.\n");
        return -1;
    }

    glfwWindowHint(GLFW_SAMPLES, 4);
    g_window = glfwCreateWindow(
        800, 680,
        "Lab 1 - Demo 2: Rainbow Octahedron Crystal (Drag: Rotate | W: Wireframe | R: Reset)",
        NULL, NULL
    );
    if (!g_window) {
        fprintf(stderr, "Error: failed to create GLFW window.\n");
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(g_window);
    glfwSwapInterval(1);

    glfwSetMouseButtonCallback(g_window, myMouseButtonCallback);
    glfwSetCursorPosCallback(g_window, myCursorPosCallback);
    glfwSetScrollCallback(g_window, myScrollCallback);
    glfwSetKeyCallback(g_window, myKeyCallback);

    /* 深海夜空背景色与基础渲染管线状态 */
    glClearColor(0.08f, 0.12f, 0.19f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_NORMALIZE);
    glShadeModel(GL_SMOOTH);

    /* 固定管线双光源 + 适度高光，突出晶体切面质感 */
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHT1);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    {
        const GLfloat globalAmbient[4] = {0.26f, 0.28f, 0.34f, 1.0f};
        const GLfloat light0Ambient[4] = {0.20f, 0.20f, 0.22f, 1.0f};
        const GLfloat light0Diffuse[4] = {0.92f, 0.92f, 0.90f, 1.0f};
        const GLfloat light0Spec[4]    = {0.55f, 0.58f, 0.65f, 1.0f};

        const GLfloat light1Ambient[4] = {0.06f, 0.08f, 0.12f, 1.0f};
        const GLfloat light1Diffuse[4] = {0.32f, 0.40f, 0.52f, 1.0f};
        const GLfloat light1Spec[4]    = {0.15f, 0.18f, 0.24f, 1.0f};

        const GLfloat matSpecular[4]   = {0.42f, 0.46f, 0.52f, 1.0f};

        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, globalAmbient);

        glLightfv(GL_LIGHT0, GL_AMBIENT, light0Ambient);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, light0Diffuse);
        glLightfv(GL_LIGHT0, GL_SPECULAR, light0Spec);

        glLightfv(GL_LIGHT1, GL_AMBIENT, light1Ambient);
        glLightfv(GL_LIGHT1, GL_DIFFUSE, light1Diffuse);
        glLightfv(GL_LIGHT1, GL_SPECULAR, light1Spec);

        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, matSpecular);
        glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 42.0f);
    }

    g_lastTime = glfwGetTime();
    return 0;
}

static void myDisplay(void)
{
    double now = glfwGetTime();
    double dt = now - g_lastTime;
    g_lastTime = now;

    if (g_autoRotate && !g_dragging) {
        g_rotY += (float)(dt * 36.0);
        if (g_rotY >= 360.0f) g_rotY -= 360.0f;
    }

    int fbWidth = 0;
    int fbHeight = 0;
    glfwGetFramebufferSize(g_window, &fbWidth, &fbHeight);
    if (fbWidth <= 0 || fbHeight <= 0) {
        return;
    }

    glViewport(0, 0, fbWidth, fbHeight);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    /* 透视投影矩阵 */
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    myPerspective(42.0, (double)fbWidth / (double)fbHeight, 0.1, 100.0);

    /* 模型视图矩阵：光源固定在相机空间，晶体随交互旋转 */
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0.0f, 0.0f, -g_distance);

    {
        const GLfloat keyLightPos[4]  = { 1.2f,  1.6f,  2.2f, 0.0f};
        const GLfloat fillLightPos[4] = {-1.8f, -0.9f,  0.8f, 0.0f};
        glLightfv(GL_LIGHT0, GL_POSITION, keyLightPos);
        glLightfv(GL_LIGHT1, GL_POSITION, fillLightPos);
    }

    glRotatef(g_rotX, 1.0f, 0.0f, 0.0f);
    glRotatef(g_rotY, 0.0f, 1.0f, 0.0f);

    /* 1. 绘制彩色实心晶体（开启线框叠加时使用多边形偏移防止深度冲突） */
    glEnable(GL_LIGHTING);
    if (g_showWireframe) {
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.0f, 1.0f);
    }
    drawCrystalFaces(1);
    if (g_showWireframe) {
        glDisable(GL_POLYGON_OFFSET_FILL);
    }

    /* 2. 可选叠加高对比度三角网格线框，用于观察八面体拓扑面片 */
    if (g_showWireframe) {
        glDisable(GL_LIGHTING);
        glEnable(GL_LINE_SMOOTH);
        glLineWidth(2.0f);
        glColor3f(0.95f, 0.97f, 1.0f);
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        drawCrystalFaces(0);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glLineWidth(1.0f);
        glDisable(GL_LINE_SMOOTH);
    }
}

static void myClose(void)
{
    if (g_window) {
        glfwDestroyWindow(g_window);
        g_window = NULL;
    }
    glfwTerminate();
}

int main(void)
{
    if (myInit() != 0) {
        return -1;
    }

    while (!glfwWindowShouldClose(g_window)) {
        myDisplay();
        glfwSwapBuffers(g_window);
        glfwPollEvents();
    }

    myClose();
    return 0;
}
