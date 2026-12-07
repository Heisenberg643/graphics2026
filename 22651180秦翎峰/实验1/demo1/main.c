#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#endif

#include <GLFW/glfw3.h>
#include <stdio.h>

static GLFWwindow *g_window = NULL;

static void myKeyCallback(GLFWwindow *window, int key, int scancode, int action, int mods)
{
    (void)scancode;
    (void)mods;
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}

static int myInit(void)
{
    if (!glfwInit()) {
        fprintf(stderr, "Error: failed to initialize GLFW.\n");
        return -1;
    }

    g_window = glfwCreateWindow(640, 480, "Lab 1 - Demo 1: Centered Square", NULL, NULL);
    if (!g_window) {
        fprintf(stderr, "Error: failed to create GLFW window.\n");
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(g_window);
    glfwSwapInterval(1);
    glfwSetKeyCallback(g_window, myKeyCallback);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    return 0;
}

static void myDisplay(void)
{
    int fbWidth = 0;
    int fbHeight = 0;
    glfwGetFramebufferSize(g_window, &fbWidth, &fbHeight);
    if (fbWidth <= 0 || fbHeight <= 0) {
        return;
    }

    /* 使用窗口短边构造居中正方形视口，避免非正方形窗口导致图形拉伸 */
    int side = (fbWidth < fbHeight) ? fbWidth : fbHeight;
    int offsetX = (fbWidth - side) / 2;
    int offsetY = (fbHeight - side) / 2;

    glViewport(offsetX, offsetY, side, side);
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-1.0, 1.0, -1.0, 1.0, -1.0, 1.0);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    /* 按逆时针顺序绘制边长为 1.0 的居中白色实心正方形 */
    glColor3f(1.0f, 1.0f, 1.0f);
    glBegin(GL_POLYGON);
        glVertex2f(-0.5f, -0.5f);
        glVertex2f( 0.5f, -0.5f);
        glVertex2f( 0.5f,  0.5f);
        glVertex2f(-0.5f,  0.5f);
    glEnd();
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
