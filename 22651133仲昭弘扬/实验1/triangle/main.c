#include <GLFW/glfw3.h>
#include <stdio.h>
#include <math.h>

static double rotation;
static double previous_angle;
static int tracking;

static void drag(GLFWwindow *window, double x, double y)
{
    int width, height;
    glfwGetWindowSize(window, &width, &height);
    double dx = x - width * 0.5;
    double dy = height * 0.5 - y;
    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) != GLFW_PRESS ||
        dx * dx + dy * dy < 9.0) {
        tracking = 0;
        return;
    }

    double angle = atan2(dy, dx);
    if (tracking)
        rotation = remainder(rotation + angle - previous_angle, 2.0 * acos(-1.0));
    previous_angle = angle;
    tracking = 1;
}

static void mouse_button(GLFWwindow *window, int button, int action, int mods)
{
    (void)mods;
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;
    tracking = 0;
    if (action == GLFW_PRESS) {
        double x, y;
        glfwGetCursorPos(window, &x, &y);
        drag(window, x, y);
    }
}

int main(void)
{
    if (!glfwInit()) {
        fputs("GLFW initialization failed.\n", stderr);
        return 1;
    }
    GLFWwindow *window = glfwCreateWindow(640, 480, "Color Triangle - Left Drag", NULL, NULL);
    if (!window) {
        fputs("Window creation failed.\n", stderr);
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    glfwSetMouseButtonCallback(window, mouse_button);
    glfwSetCursorPosCallback(window, drag);
    glClearColor(0.06f, 0.07f, 0.10f, 1.0f);
    while (!glfwWindowShouldClose(window)) {
        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        int side = width < height ? width : height;
        glViewport((width - side) / 2, (height - side) / 2, side, side);
        glClear(GL_COLOR_BUFFER_BIT);
        glLoadIdentity();
        glRotated(rotation * 180.0 / acos(-1.0), 0.0, 0.0, 1.0);
        glBegin(GL_TRIANGLES);
        glColor3f(1.0f, 0.23f, 0.18f);
        glVertex2f(0.0f, 0.72f);
        glColor3f(0.20f, 0.90f, 0.43f);
        glVertex2f(-0.62f, -0.36f);
        glColor3f(0.20f, 0.48f, 1.0f);
        glVertex2f(0.62f, -0.36f);
        glEnd();
        glfwSwapBuffers(window);
        glfwWaitEvents();
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
