// Corrected version of the GLFW "Hello Window" example.
// See README.md for the list of fixes applied to the original snippet.

#include <glad/glad.h>   // fixed: OpenGL function loader (required for glClear etc.)
#include <GLFW/glfw3.h>

int main(void)
{
    GLFWwindow* window;                       // fixed: GLFwwindow -> GLFWwindow

    if (!glfwInit())                          // fixed: mismatched parentheses
        return -1;

    // Create the window first, then check whether it was created successfully.
    window = glfwCreateWindow(640, 480, "Hello World", NULL, NULL);
    if (!window)                              // fixed: original logic was reversed
    {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);

    // fixed: load OpenGL function pointers before calling any GL function
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        glfwTerminate();
        return -1;
    }

    // Render loop
    while (!glfwWindowShouldClose(window))    // fixed: glfwwindowShouldClose -> glfwWindowShouldClose
    {
        glClear(GL_COLOR_BUFFER_BIT);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;                                 // fixed: missing return value
}
