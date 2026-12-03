#include <GL/freeglut.h>

static void display(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    glColor3f(1.0f, 1.0f, 1.0f);
    glBegin(GL_POLYGON);
        glVertex2f(-0.5f, -0.5f);
        glVertex2f(-0.5f,  0.5f);
        glVertex2f( 0.5f,  0.5f);
        glVertex2f( 0.5f, -0.5f);
    glEnd();
    glutSwapBuffers();
}

static void reshape(int width, int height)
{
    /* Center a square viewport so resizing does not stretch the polygon. */
    int side = width < height ? width : height;
    glViewport((width - side) / 2, (height - side) / 2, side, side);
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_RGB | GLUT_DOUBLE);
    glutInitWindowSize(640, 480);
    glutCreateWindow("Homework 01 - OpenGL Square");
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glutReshapeFunc(reshape);
    glutDisplayFunc(display);
    glutMainLoop();
    return 0;
}
