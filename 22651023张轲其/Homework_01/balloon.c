#include <GL/freeglut.h>
#include <math.h>

typedef struct { float x, y, z; } Point;
typedef struct { float y, radius; } Ring;
enum { SIDES = 12 };
static const Ring profile[] = {
    {-0.62f,0.20f}, {-0.40f,0.36f}, {0.02f,0.68f}, {0.41f,0.86f},
    {0.72f,0.84f}, {0.96f,0.67f}, {1.14f,0.38f}, {1.19f,0.13f}
};
enum { RINGS = sizeof(profile)/sizeof(profile[0]) };
static float pitch = 9, yaw = 18;
static int dragging, lastX, lastY, mesh;

static Point ringPoint(int k, int j)
{
    double a = (j % SIDES) * (6.283185307179586 / SIDES);
    Point p = {profile[k].radius*(float)cos(a), profile[k].y,
               profile[k].radius*(float)sin(a)};
    return p;
}

/* Flat normal: every vertex of a cloth panel shares the same normal. */
static void quad(Point a, Point b, Point c, Point d)
{
    Point u={b.x-a.x,b.y-a.y,b.z-a.z}, v={c.x-a.x,c.y-a.y,c.z-a.z};
    glNormal3f(u.y*v.z-u.z*v.y, u.z*v.x-u.x*v.z, u.x*v.y-u.y*v.x);
    glBegin(GL_QUADS);
    glVertex3f(a.x,a.y,a.z); glVertex3f(b.x,b.y,b.z);
    glVertex3f(c.x,c.y,c.z); glVertex3f(d.x,d.y,d.z);
    glEnd();
}

static void envelope(int outlines)
{
    const float cloth[][3] = {{0.82f,0.26f,0.14f},{1.0f,0.85f,0.60f},
                              {0.13f,0.47f,0.46f},{1.0f,0.85f,0.60f}};
    for(int k=0;k<RINGS-1;k++) for(int j=0;j<SIDES;j++) {
        if (!outlines) glColor3fv(cloth[j%4]);
        quad(ringPoint(k,j),ringPoint(k+1,j),ringPoint(k+1,j+1),ringPoint(k,j+1));
    }
    for(int top=0;top<=1;top++) {
        if (!outlines) glColor3f(0.52f,0.24f,0.14f);
        glNormal3f(0,top?1:-1,0);
        glBegin(GL_POLYGON);
        for(int j=0;j<SIDES;j++) {
            Point p=ringPoint(top?RINGS-1:0,top?SIDES-j:j);
            glVertex3f(p.x,p.y,p.z);
        }
        glEnd();
    }
}

static void box(float y,float w,float h,float d)
{
    glPushMatrix(); glTranslatef(0,y,0); glScalef(w,h,d);
    glutSolidCube(1); glPopMatrix();
}

static void display(void)
{
    const GLfloat light[]={-0.4f,0.8f,1,0};
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glLightfv(GL_LIGHT0,GL_POSITION,light);
    glRotatef(pitch,1,0,0); glRotatef(yaw,0,1,0);
    glEnable(GL_LIGHTING);
    if(mesh) { glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1,1); }
    envelope(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    if(mesh) {
        glDisable(GL_LIGHTING); glColor3f(0.16f,0.20f,0.18f);
        glPolygonMode(GL_FRONT_AND_BACK,GL_LINE); envelope(1);
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL); glEnable(GL_LIGHTING);
    }
    glColor3f(0.65f,0.34f,0.14f); box(-1.09f,0.39f,0.24f,0.32f);
    glColor3f(0.42f,0.20f,0.10f); box(-0.98f,0.42f,0.055f,0.35f);
    glDisable(GL_LIGHTING); glColor3f(0.32f,0.25f,0.20f);
    glLineWidth(2); glBegin(GL_LINES);
    for(int x=-1;x<=1;x+=2) for(int z=-1;z<=1;z+=2) {
        glVertex3f(x*0.14f,-0.61f,z*0.14f);
        glVertex3f(x*0.19f,-0.98f,z*0.15f);
    }
    glEnd(); glLineWidth(1); glutSwapBuffers();
}

static void reshape(int w,int h)
{
    float aspect=(float)(w?w:1)/(h?h:1), r=1.45f;
    glViewport(0,0,w,h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    if(aspect>=1) glOrtho(-r*aspect,r*aspect,-r,r,-4,4);
    else glOrtho(-r,r,-r/aspect,r/aspect,-4,4);
    glMatrixMode(GL_MODELVIEW);
}

static void mouse(int button,int state,int x,int y)
{
    if(button==GLUT_LEFT_BUTTON) {
        dragging=(state==GLUT_DOWN); lastX=x; lastY=y;
    }
}

static void motion(int x,int y)
{
    if (!dragging) return;
    yaw += (x-lastX)*0.5f; pitch += (y-lastY)*0.5f;
    if(pitch>85) pitch=85;
    if(pitch<-85) pitch=-85;
    lastX=x; lastY=y; glutPostRedisplay();
}

static void key(unsigned char k,int x,int y)
{
    (void)x; (void)y;
    if(k=='w'||k=='W') mesh=!mesh;
    if(k=='r'||k=='R') { pitch=9; yaw=18; mesh=0; }
    if(k==27) glutLeaveMainLoop();
    glutPostRedisplay();
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    glutInit(&argc,argv); glutInitDisplayMode(GLUT_DOUBLE|GLUT_RGB|GLUT_DEPTH);
    glutInitWindowSize(720,600); glutCreateWindow("Homework 01 - Hot Air Balloon");
    glClearColor(0.90f,0.94f,0.94f,1); glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHT0); glEnable(GL_COLOR_MATERIAL); glEnable(GL_NORMALIZE);
    { const GLfloat ambient[]={0.38f,0.38f,0.38f,1};
      glLightModelfv(GL_LIGHT_MODEL_AMBIENT,ambient); }
    glutDisplayFunc(display); glutReshapeFunc(reshape); glutMouseFunc(mouse);
    glutMotionFunc(motion); glutKeyboardFunc(key); glutMainLoop(); return 0;
}
