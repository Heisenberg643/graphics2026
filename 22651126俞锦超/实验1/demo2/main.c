#include <GLFW/glfw3.h>
#include <math.h>
#include <stdio.h>

#define PI_F 3.14159265358979323846f

/* 全局窗口句柄：myInit() 创建，绘制代码通过它操作窗口 */
GLFWwindow* window = NULL;

/* ---------------------------------------------------------------- */
/* 交互状态：鼠标左键拖拽改变物体旋转角（单位：度）                  */
/* ---------------------------------------------------------------- */
static float  g_rotX = 25.0f;   /* 绕 X 轴（俯仰） */
static float  g_rotY = -40.0f;  /* 绕 Y 轴（偏航） */
static int    g_dragging = 0;
static double g_lastX = 0.0;
static double g_lastY = 0.0;

typedef struct { GLfloat x, y, z; } Vec3;

typedef struct {
    Vec3 pos;
    Vec3 color;
} Vertex;

/* 三棱锥（四面体）顶点
 * 顶部红、左前绿、右前蓝，与参考图的三色渐变一致；
 * 第 4 个顶点藏在后方，补一个黄色用来闭合立体。 */
static const Vertex kVertices[4] = {
    {{ 0.00f,  1.15f,  0.00f}, {1.00f, 0.03f, 0.03f}}, /* 0: 红（顶） */
    {{-0.95f, -0.60f,  0.60f}, {0.03f, 1.00f, 0.05f}}, /* 1: 绿（左前） */
    {{ 0.95f, -0.60f,  0.60f}, {0.03f, 0.10f, 1.00f}}, /* 2: 蓝（右前） */
    {{ 0.00f, -0.60f, -1.00f}, {1.00f, 0.85f, 0.03f}}, /* 3: 黄（后） */
};

/* 四面体的 4 个三角面（顶点索引） */
static const int kFaces[4][3] = {
    {0, 1, 2}, /* 正面：红-绿-蓝，正好对应参考图 */
    {0, 2, 3}, /* 右侧面 */
    {0, 3, 1}, /* 左侧面 */
    {1, 2, 3}, /* 底面 */
};

/* ---------------------------------------------------------------- */
/* 小工具                                                            */
/* ---------------------------------------------------------------- */
static Vec3 vec3Sub(Vec3 a, Vec3 b)
{
    Vec3 r = {a.x - b.x, a.y - b.y, a.z - b.z};
    return r;
}

static Vec3 vec3Cross(Vec3 a, Vec3 b)
{
    Vec3 r = {a.y * b.z - a.z * b.y,
              a.z * b.x - a.x * b.z,
              a.x * b.y - a.y * b.x};
    return r;
}

static float vec3Dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static void vec3Normalize(Vec3* v)
{
    float len = sqrtf(vec3Dot(*v, *v));
    if (len > 1e-6f)
    {
        v->x /= len;
        v->y /= len;
        v->z /= len;
    }
}

/* 用 glFrustum 手工构造透视投影（GLU 的 gluPerspective 不保证可用） */
static void myPerspective(GLfloat fovYDeg, GLfloat aspect, GLfloat zNear, GLfloat zFar)
{
    GLfloat top = zNear * tanf(fovYDeg * PI_F / 360.0f);
    GLfloat right = top * aspect;
    glFrustum(-right, right, -top, top, zNear, zFar);
}

/* ---------------------------------------------------------------- */
/* 自定义绘制函数：画一个带顶点颜色渐变的旋转三棱锥                  */
/* ---------------------------------------------------------------- */
void myDisplay(void)
{
    int fbW = 0;
    int fbH = 1;
    glfwGetFramebufferSize(window, &fbW, &fbH);
    if (fbH <= 0)
        fbH = 1;

    glViewport(0, 0, fbW, fbH);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    /* 投影：45° 透视，随窗口宽高比更新 */
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    myPerspective(45.0f, (GLfloat)fbW / (GLfloat)fbH, 0.1f, 100.0f);

    /* 相机：把物体推到 z = -4.2，再套用鼠标产生的旋转 */
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0.0f, 0.0f, -4.2f);

    /* 方向光固定在相机空间，不随物体旋转 */
    {
        const GLfloat lightPos[4] = {0.5f, 0.9f, 1.4f, 0.0f};
        glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    }

    glRotatef(g_rotX, 1.0f, 0.0f, 0.0f);
    glRotatef(g_rotY, 0.0f, 1.0f, 0.0f);

    glShadeModel(GL_SMOOTH);

    for (int f = 0; f < 4; ++f)
    {
        const Vertex* a = &kVertices[kFaces[f][0]];
        const Vertex* b = &kVertices[kFaces[f][1]];
        const Vertex* c = &kVertices[kFaces[f][2]];

        /* 面法线：叉积后朝外，供固定管线光照使用 */
        Vec3 n = vec3Cross(vec3Sub(b->pos, a->pos), vec3Sub(c->pos, a->pos));
        Vec3 center = {(a->pos.x + b->pos.x + c->pos.x) / 3.0f,
                       (a->pos.y + b->pos.y + c->pos.y) / 3.0f,
                       (a->pos.z + b->pos.z + c->pos.z) / 3.0f};
        if (vec3Dot(n, center) < 0.0f)
        {
            n.x = -n.x;
            n.y = -n.y;
            n.z = -n.z;
        }
        vec3Normalize(&n);

        glBegin(GL_TRIANGLES);
        glNormal3f(n.x, n.y, n.z);

        glColor3f(a->color.x, a->color.y, a->color.z);
        glVertex3f(a->pos.x, a->pos.y, a->pos.z);

        glColor3f(b->color.x, b->color.y, b->color.z);
        glVertex3f(b->pos.x, b->pos.y, b->pos.z);

        glColor3f(c->color.x, c->color.y, c->color.z);
        glVertex3f(c->pos.x, c->pos.y, c->pos.z);
        glEnd();
    }
}

/* ---------------------------------------------------------------- */
/* 鼠标交互                                                          */
/* ---------------------------------------------------------------- */
static void myMouseButtonCallback(GLFWwindow* win, int button, int action, int mods)
{
    (void)win;
    (void)mods;

    if (button != GLFW_MOUSE_BUTTON_LEFT)
        return;

    if (action == GLFW_PRESS)
    {
        g_dragging = 1;
        glfwGetCursorPos(window, &g_lastX, &g_lastY);
    }
    else if (action == GLFW_RELEASE)
    {
        g_dragging = 0;
    }
}

static void myCursorPosCallback(GLFWwindow* win, double xpos, double ypos)
{
    (void)win;

    if (!g_dragging)
        return;

    float dx = (float)(xpos - g_lastX);
    float dy = (float)(ypos - g_lastY);
    g_lastX = xpos;
    g_lastY = ypos;

    g_rotY += dx * 0.4f;
    g_rotX += dy * 0.4f;

    if (g_rotX > 89.0f)
        g_rotX = 89.0f;
    if (g_rotX < -89.0f)
        g_rotX = -89.0f;
}

/* ---------------------------------------------------------------- */
/* 生命周期：初始化 / 清理                                           */
/* ---------------------------------------------------------------- */
int myInit(void)
{
    if (!glfwInit())
    {
        fprintf(stderr, "Failed to initialize GLFW\n");
        return -1;
    }

    glfwWindowHint(GLFW_SAMPLES, 4); /* 4x MSAA 抗锯齿 */
    window = glfwCreateWindow(800, 800, "RGB Tetrahedron - drag to rotate", NULL, NULL);
    if (!window)
    {
        fprintf(stderr, "Failed to create GLFW window\n");
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    glfwSetMouseButtonCallback(window, myMouseButtonCallback);
    glfwSetCursorPosCallback(window, myCursorPosCallback);

    /* 固定管线状态 */
    glClearColor(0.10f, 0.43f, 0.61f, 1.0f); /* 参考图的背景蓝 */
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);

    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_NORMALIZE);

    {
        const GLfloat ambient[4]  = {0.35f, 0.35f, 0.35f, 1.0f};
        const GLfloat diffuse[4]  = {0.85f, 0.85f, 0.85f, 1.0f};
        const GLfloat specular[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        const GLfloat modelAmbient[4] = {0.25f, 0.25f, 0.25f, 1.0f};

        glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
        glLightfv(GL_LIGHT0, GL_SPECULAR, specular);
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, modelAmbient);
    }

    return 0;
}

void myClose(void)
{
    if (window)
    {
        glfwDestroyWindow(window);
        window = NULL;
    }
    glfwTerminate();
}

int main(void)
{
    if (myInit() != 0)
        return -1;

    while (!glfwWindowShouldClose(window))
    {
        myDisplay();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    myClose();
    return 0;
}
