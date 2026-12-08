#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

int main(void)
{
    GLFWwindow* window;

    if (!glfwInit())
        return -1;

    window = glfwCreateWindow(600, 600, "Gradient Pyramid", NULL, NULL);
    if (!window)
    {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glEnable(GL_DEPTH_TEST);

    while (!glfwWindowShouldClose(window))
    {
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glLoadIdentity();
        glRotatef((float)glfwGetTime() * 50.0f, 0.6f, 1.0f, 0.0f);

        // 4 个顶点对应颜色：A=红，B=绿，C=蓝，D=黄
        glBegin(GL_TRIANGLES);
            // 正面：A - B - C
            glColor3f(1.0f, 0.0f, 0.0f); glVertex3f( 0.0f,   0.55f,  0.0f);
            glColor3f(0.0f, 1.0f, 0.0f); glVertex3f(-0.48f, -0.35f,  0.28f);
            glColor3f(0.0f, 0.0f, 1.0f); glVertex3f( 0.48f, -0.35f,  0.28f);

            // 右后侧面：A - C - D
            glColor3f(1.0f, 0.0f, 0.0f); glVertex3f( 0.0f,   0.55f,  0.0f);
            glColor3f(0.0f, 0.0f, 1.0f); glVertex3f( 0.48f, -0.35f,  0.28f);
            glColor3f(1.0f, 1.0f, 0.0f); glVertex3f( 0.0f,  -0.35f, -0.55f);

            // 左后侧面：A - D - B
            glColor3f(1.0f, 0.0f, 0.0f); glVertex3f( 0.0f,   0.55f,  0.0f);
            glColor3f(1.0f, 1.0f, 0.0f); glVertex3f( 0.0f,  -0.35f, -0.55f);
            glColor3f(0.0f, 1.0f, 0.0f); glVertex3f(-0.48f, -0.35f,  0.28f);

            // 底面：B - D - C
            glColor3f(0.0f, 1.0f, 0.0f); glVertex3f(-0.48f, -0.35f,  0.28f);
            glColor3f(1.0f, 1.0f, 0.0f); glVertex3f( 0.0f,  -0.35f, -0.55f);
            glColor3f(0.0f, 0.0f, 1.0f); glVertex3f( 0.48f, -0.35f,  0.28f);
        glEnd();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;
}