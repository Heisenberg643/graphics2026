#include <GLFW/glfw3.h>
#include <stdio.h>

int main(void)
{
    if (!glfwInit()) {
        fputs("GLFW initialization failed.\n", stderr);
        return 1;
    }
    GLFWwindow *window = glfwCreateWindow(640, 480, "Blue Square", NULL, NULL);
    if (!window) {
        fputs("Window creation failed.\n", stderr);
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);
    glClearColor(0.06f, 0.07f, 0.10f, 1.0f);
    while (!glfwWindowShouldClose(window)) {
        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        int side = width < height ? width : height;
        glViewport((width - side) / 2, (height - side) / 2, side, side);
        glClear(GL_COLOR_BUFFER_BIT);
        glColor3f(0.10f, 0.45f, 1.0f);
        glBegin(GL_QUADS);
        glVertex2f(-0.5f, -0.5f);
        glVertex2f(0.5f, -0.5f);
        glVertex2f(0.5f, 0.5f);
        glVertex2f(-0.5f, 0.5f);
        glEnd();
        glfwSwapBuffers(window);
        glfwWaitEvents();
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
