// ============================================================================
// 期末大作业：交互式粒子动画特效（OpenGL 3.3）
// 作者：董浩 22651235
// 说明：
//   CPU 粒子系统 + GPU 点精灵渲染 + 加法混合辉光。
//   四种发射器：喷泉 / 爆炸 / 螺旋 / 星云；粒子受重力、阻尼、涡旋力影响，
//   颜色沿生命期渐变；鼠标点击在三维空间发射爆炸；轨道相机拖拽/缩放。
//   依赖：GLFW + GLAD（随项目提供），无第三方库。
// ============================================================================
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <cstdio>
#include <cmath>
#include <algorithm>
#include <vector>
#include <string>
#include <fstream>

// ---------------------------------------------------------------------------
// 向量 / 矩阵（列主序）
// ---------------------------------------------------------------------------
struct Vec3 {
    float x,y,z;
    Vec3(float x_=0,float y_=0,float z_=0):x(x_),y(y_),z(z_){}
    Vec3 operator+(const Vec3&o)const{return Vec3(x+o.x,y+o.y,z+o.z);}
    Vec3 operator-(const Vec3&o)const{return Vec3(x-o.x,y-o.y,z-o.z);}
    Vec3 operator*(float s)const{return Vec3(x*s,y*s,z*s);}
};
static Vec3 cross(const Vec3&a,const Vec3&b){return Vec3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);}
static float dot(const Vec3&a,const Vec3&b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static Vec3 normalize(Vec3 v){float l=std::sqrt(dot(v,v));return l>1e-6f?v*(1/l):Vec3();}
struct Mat4{
    float m[16];
    explicit Mat4(bool id=true){for(int i=0;i<16;++i)m[i]=0;if(id){m[0]=m[5]=m[10]=m[15]=1;}}
    static Mat4 multiply(const Mat4&a,const Mat4&b){Mat4 r(false);for(int c=0;c<4;++c)for(int row=0;row<4;++row){float s=0;for(int k=0;k<4;++k)s+=a.m[k*4+row]*b.m[c*4+k];r.m[c*4+row]=s;}return r;}
    static Mat4 perspective(float fovy,float asp,float n,float f){float t=1/std::tan(fovy*0.5f);Mat4 r(false);r.m[0]=t/asp;r.m[5]=t;r.m[10]=(f+n)/(n-f);r.m[11]=-1;r.m[14]=(2*f*n)/(n-f);return r;}
    static Mat4 lookAt(const Vec3&e,const Vec3&c,const Vec3&u){Vec3 f=normalize(c-e),s=normalize(cross(f,u)),v=cross(s,f);Mat4 r;r.m[0]=s.x;r.m[4]=s.y;r.m[8]=s.z;r.m[12]=-dot(s,e);r.m[1]=v.x;r.m[5]=v.y;r.m[9]=v.z;r.m[13]=-dot(v,e);r.m[2]=-f.x;r.m[6]=-f.y;r.m[10]=-f.z;r.m[14]=dot(f,e);return r;}
};
static Mat4 operator*(const Mat4&a,const Mat4&b){return Mat4::multiply(a,b);}

// ---------------------------------------------------------------------------
// 着色器
// ---------------------------------------------------------------------------
static GLuint compileShader(GLenum type,const char*src){
    GLuint s=glCreateShader(type);glShaderSource(s,1,&src,nullptr);glCompileShader(s);
    GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[1024];glGetShaderInfoLog(s,1024,nullptr,log);std::fprintf(stderr,"着色器编译失败: %s\n",log);}
    return s;
}
static GLuint createProgram(const char*vs,const char*fs){
    GLuint p=glCreateProgram();glAttachShader(p,compileShader(GL_VERTEX_SHADER,vs));glAttachShader(p,compileShader(GL_FRAGMENT_SHADER,fs));glLinkProgram(p);
    GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok){char log[1024];glGetProgramInfoLog(p,1024,nullptr,log);std::fprintf(stderr,"着色器链接失败: %s\n",log);}
    return p;
}

// 粒子着色器：位置(3)+颜色(3)+大小(1)+生命(1)
static const char* P_VS=R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aColor;
layout(location=2) in float aSize;
layout(location=3) in float aLife;
uniform mat4 uView,uProj;
uniform float uPointScale;
out vec3 vColor;
out float vLife;
void main(){
    vColor=aColor; vLife=aLife;
    vec4 viewPos=uView*vec4(aPos,1.0);
    gl_Position=uProj*viewPos;
    gl_PointSize=clamp(aSize*uPointScale/max(-viewPos.z,0.1),1.0,64.0);
}
)";
// 点精灵：圆形软边 + 中心高亮，加法混合
static const char* P_FS=R"(
#version 330 core
in vec3 vColor; in float vLife;
out vec4 FragColor;
void main(){
    vec2 uv=gl_PointCoord*2.0-1.0;
    float r=dot(uv,uv);
    if(r>1.0) discard;
    float core=pow(1.0-r,2.2);        // 中心亮、边缘柔
    float fade=clamp(vLife,0.0,1.0);  // 生命末尾渐隐
    FragColor=vec4(vColor*core*fade, core*fade);
}
)";

// 网格地面着色器
static const char* G_VS=R"(
#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uView,uProj;
void main(){ gl_Position=uProj*uView*vec4(aPos,1.0); }
)";
static const char* G_FS=R"(
#version 330 core
out vec4 FragColor;
void main(){ FragColor=vec4(0.12,0.18,0.28,1.0); }
)";

// HUD 文字着色器（复用字符图集）
static const char* T_VS=R"(
#version 330 core
layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUv;
out vec2 vUv; uniform mat4 uOrtho;
void main(){ vUv=aUv; gl_Position=uOrtho*vec4(aPos,0.0,1.0); }
)";
static const char* T_FS=R"(
#version 330 core
in vec2 vUv; out vec4 FragColor;
uniform sampler2D uTex; uniform vec3 uColor;
void main(){ float a=texture(uTex,vUv).a; FragColor=vec4(uColor,a); }
)";

// ---------------------------------------------------------------------------
// 粒子系统
// ---------------------------------------------------------------------------
struct Particle{
    Vec3 pos,vel,color,color0,color1;
    float life,maxLife,size;
};
enum class Emitter { FOUNTAIN, EXPLOSION, VORTEX, GALAXY };

static const int MAX_PARTICLES = 30000;
static std::vector<Particle> gParticles;
static size_t gCount = 0;
static Emitter gEmitter = Emitter::FOUNTAIN;
static float gGravity = 3.0f;
static float gDrag = 0.35f;
static float gSpawnRate = 900.0f;   // 每秒发射数
static float gSize = 1.0f;
static int   gAlive = 0;

// 随机工具
static float rnd(){
    static unsigned int s=123456789u;
    s=s*1664525u+1013904223u;
    return (s>>8)/16777216.0f;
}
static float rndR(float a,float b){return a+(b-a)*rnd();}
static Vec3 palette(float t){
    // 火焰色带：红→橙→黄→白
    if(t<0.33f) return Vec3(1.0f, rndR(0.15f,0.4f), 0.05f);
    if(t<0.66f) return Vec3(1.0f, rndR(0.45f,0.7f), rndR(0.05f,0.2f));
    return Vec3(1.0f, rndR(0.75f,1.0f), rndR(0.4f,0.8f));
}
static void spawnParticle(const Vec3&pos,const Vec3&vel,float life,float size,const Vec3&c0,const Vec3&c1){
    if(gCount>=MAX_PARTICLES) return;
    Particle&p=gParticles[gCount++];
    p.pos=pos; p.vel=vel; p.life=life; p.maxLife=life; p.size=size; p.color0=c0; p.color1=c1;
    p.color=c0;
}

// 各发射器：发射一批新粒子
static void emitBatch(float dt){
    int num=(int)(gSpawnRate*dt+0.5f);
    for(int i=0;i<num;++i){
        if(gEmitter==Emitter::FOUNTAIN){
            float a=rndR(0,6.2831853f), r=rndR(0,0.35f);
            Vec3 p(r*std::cos(a),0.0f,r*std::sin(a));
            Vec3 v(rndR(-0.5f,0.5f),rndR(4.5f,7.0f),rndR(-0.5f,0.5f));
            spawnParticle(p,v,rndR(1.0f,1.8f),rndR(0.18,0.32),Vec3(1.0f,0.85f,0.35f),Vec3(1.0f,0.25f,0.05f));
        }else if(gEmitter==Emitter::VORTEX){
            float a=rndR(0,6.2831853f), r=rndR(0.6f,1.6f);
            Vec3 p(r*std::cos(a),rndR(-0.2f,0.2f),r*std::sin(a));
            Vec3 v(-r*std::sin(a)*2.2f,rndR(0.5f,1.6f),r*std::cos(a)*2.2f);
            Vec3 c0=palette(rnd());
            spawnParticle(p,v,rndR(1.5f,2.8f),rndR(0.16,0.28),c0,Vec3(c0.x*0.3f,c0.y*0.2f,c0.z*0.6f));
        }else if(gEmitter==Emitter::GALAXY){
            float a=rndR(0,6.2831853f), r=rndR(0.2f,2.4f);
            Vec3 p(r*std::cos(a),rndR(-0.15f,0.15f)*r,r*std::sin(a));
            float speed=2.6f/std::sqrt(r+0.4f);
            Vec3 v(-std::sin(a)*speed,rndR(-0.1f,0.1f),std::cos(a)*speed);
            Vec3 c0=Vec3(rndR(0.75f,1.0f),rndR(0.85f,1.0f),1.0f);
            spawnParticle(p,v,rndR(3.0f,5.0f),rndR(0.14,0.24),c0,Vec3(0.25f,0.40f,0.9f));
        }else{ // EXPLOSION：持续小爆炸
            Vec3 p(0,0.6f,0);
            for(int k=0;k<3;++k){
                float a=rndR(0,6.2831853f), z=rndR(-1,1);
                Vec3 d(std::sqrt(1-z*z)*std::cos(a),z,std::sqrt(1-z*z)*std::sin(a));
                float sp=rndR(2.0f,5.0f);
                Vec3 c0=palette(rnd());
                spawnParticle(p,d*sp,rndR(0.7f,1.4f),rndR(0.20,0.34),c0,Vec3(0.4f,0.05f,0.02f));
            }
        }
    }
}

// 一次性爆炸：在指定位置爆发一团粒子
static void burst(const Vec3&center){
    for(int i=0;i<1200 && gCount<MAX_PARTICLES;++i){
        float a=rndR(0,6.2831853f), z=rndR(-1,1);
        Vec3 d(std::sqrt(1-z*z)*std::cos(a),z,std::sqrt(1-z*z)*std::sin(a));
        float sp=rndR(1.5f,6.5f);
        Vec3 c0=palette(rnd());
        spawnParticle(center,d*sp,rndR(0.6f,1.6f),rndR(0.22,0.40),c0,Vec3(0.35f,0.05f,0.02f));
    }
}

// 更新粒子物理
static void updateParticles(float dt){
    gSpawnRate = gSpawnRate; // 保留参数
    emitBatch(dt);
    // 漩涡中心力（对 VORTEX/GALAXY）
    bool swirl=(gEmitter==Emitter::VORTEX||gEmitter==Emitter::GALAXY);
    size_t w=0;
    for(size_t i=0;i<gCount;++i){
        Particle&p=gParticles[i];
        p.life-=dt;
        if(p.life<=0.0f) continue;
        if(swirl){
            // 向中心的向心力 + 切向扰动，维持旋涡形态
            Vec3 toCenter=Vec3(-p.pos.x,0,-p.pos.z);
            float dist=std::sqrt(dot(toCenter,toCenter));
            if(dist>0.001f) p.vel=p.vel+toCenter*(0.35f*dt);
            p.vel.y += (gEmitter==Emitter::VORTEX? 0.6f:0.0f)*dt;
        }
        p.vel.y-=gGravity*dt*(gEmitter==Emitter::FOUNTAIN||gEmitter==Emitter::EXPLOSION?1.0f:0.25f);
        p.vel=p.vel*(1.0f-gDrag*dt);
        p.pos=p.pos+p.vel*dt;
        // 地面反弹（仅喷泉/爆炸）
        if((gEmitter==Emitter::FOUNTAIN||gEmitter==Emitter::EXPLOSION) && p.pos.y<-1.5f){
            p.pos.y=-1.5f; p.vel.y=-p.vel.y*0.35f; p.vel.x*=0.7f; p.vel.z*=0.7f;
        }
        float t=1.0f-p.life/p.maxLife;
        p.color=p.color0*(1.0f-t)+p.color1*t;
        if(w!=i) gParticles[w]=gParticles[i];
        ++w;
    }
    gCount=w;
    gAlive=(int)w;
}

// ---------------------------------------------------------------------------
// 全局状态
// ---------------------------------------------------------------------------
static float gYaw=0.6f,gPitch=0.3f,gDist=9.0f;
static bool gDragging=false,gAutoRotate=true;
static double gLastX=0,gLastY=0;
static bool gPaused=false;
static int gWinW=1280,gWinH=800;
static GLuint gVao=0,gVbo=0,gFontTex=0;
static std::vector<float> gVertexData;   // 交错：pos(3) color(3) size(1) life(1) = 8

static void keyCallback(GLFWwindow*w,int key,int,int action,int){
    if(action!=GLFW_PRESS) return;
    switch(key){
        case GLFW_KEY_1: gEmitter=Emitter::FOUNTAIN; gCount=0; break;
        case GLFW_KEY_2: gEmitter=Emitter::EXPLOSION; gCount=0; break;
        case GLFW_KEY_3: gEmitter=Emitter::VORTEX; gCount=0; break;
        case GLFW_KEY_4: gEmitter=Emitter::GALAXY; gCount=0; break;
        case GLFW_KEY_SPACE: gPaused=!gPaused; break;
        case GLFW_KEY_A: gAutoRotate=!gAutoRotate; break;
        case GLFW_KEY_G: gGravity=gGravity>0.1f?0.0f:3.0f; break;
        case GLFW_KEY_R: gYaw=0.6f;gPitch=0.3f;gDist=9.0f;gCount=0; break;
        case GLFW_KEY_UP:    gSize=std::min(3.0f,gSize+0.15f); break;
        case GLFW_KEY_DOWN:  gSize=std::max(0.3f,gSize-0.15f); break;
        case GLFW_KEY_RIGHT: gSpawnRate=std::min(3000.0f,gSpawnRate+200); break;
        case GLFW_KEY_LEFT:  gSpawnRate=std::max(100.0f,gSpawnRate-200); break;
        case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(w,GLFW_TRUE); break;
    }
}
static void cursorCallback(GLFWwindow*,double x,double y){
    if(!gDragging){gLastX=x;gLastY=y;return;}
    float dx=(float)(x-gLastX),dy=(float)(y-gLastY);gLastX=x;gLastY=y;
    gYaw+=dx*0.006f; gPitch-=dy*0.006f;
    gPitch=std::max(-1.45f,std::min(1.45f,gPitch));
}
static void mouseButtonCallback(GLFWwindow*,int btn,int action,int){
    if(btn==GLFW_MOUSE_BUTTON_LEFT) gDragging=(action==GLFW_PRESS);
}
static void scrollCallback(GLFWwindow*,double,double y){gDist-= (float)y*0.6f;gDist=std::max(4.0f,std::min(25.0f,gDist));}

// 点击发射爆炸：把屏幕坐标射线投到 y=0 附近
static void clickBurst(GLFWwindow*w){
    double mx,my;glfwGetCursorPos(w,&mx,&my);
    float ndcX=(float)(mx/gWinW*2-1), ndcY=(float)(1-my/gWinH*2);
    // 相机位置与朝向
    Vec3 eye(gDist*std::cos(gPitch)*std::sin(gYaw),gDist*std::sin(gPitch),gDist*std::cos(gPitch)*std::cos(gYaw));
    Vec3 center(0,0,0);
    Vec3 f=normalize(center-eye), s=normalize(cross(f,Vec3(0,1,0))), u=cross(s,f);
    float tanF=std::tan(45.0f*3.14159265f/180.0f*0.5f), asp=(float)gWinW/gWinH;
    Vec3 dir=normalize(f+s*(ndcX*tanF*asp)+u*(ndcY*tanF));
    // 求与 y=0 平面的交点
    Vec3 target(0,0,0);
    if(std::fabs(dir.y)>0.001f){float t=-eye.y/dir.y;if(t>0)target=eye+dir*t;}
    burst(target);
}

// ---------------------------------------------------------------------------
// HUD 文字（复用字符图集）
// ---------------------------------------------------------------------------
static GLuint loadFontAtlas(){
    std::ifstream f("font_atlas.bin",std::ios::binary);
    std::vector<unsigned char> data(512*256*4,0);
    if(f.is_open()) f.read((char*)data.data(),data.size());
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,512,256,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    return tex;
}
static void drawText(GLuint prog,GLuint atlas,const Mat4&ortho,float x,float y,float scale,const std::string&text,Vec3 color){
    glUseProgram(prog);glBindTexture(GL_TEXTURE_2D,atlas);
    glUniformMatrix4fv(glGetUniformLocation(prog,"uOrtho"),1,GL_FALSE,&ortho.m[0]);
    glUniform3f(glGetUniformLocation(prog,"uColor"),color.x,color.y,color.z);
    glUniform1i(glGetUniformLocation(prog,"uTex"),0);
    const float cw=32.0f/512.0f,ch=32.0f/256.0f;
    float cx=x;
    for(unsigned char c:text){
        if(c<32||c>126){cx+=scale*0.62f;continue;}
        int idx=c-32,col=idx%16,row=idx/16;
        float u0=col*cw,u1=u0+cw,vTop=(row+1)*ch,vBot=row*ch;
        float px=cx,py=y,pw=scale*0.70f,ph=scale;
        float v[6][4]={{px,py,u0,vBot},{px+pw,py,u1,vBot},{px+pw,py+ph,u1,vTop},
                       {px,py,u0,vBot},{px+pw,py+ph,u1,vTop},{px,py+ph,u0,vTop}};
        GLuint va,vb;glGenVertexArrays(1,&va);glGenBuffers(1,&vb);
        glBindVertexArray(va);glBindBuffer(GL_ARRAY_BUFFER,vb);
        glBufferData(GL_ARRAY_BUFFER,sizeof(v),v,GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)0);
        glEnableVertexAttribArray(1);glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)(2*sizeof(float)));
        glDrawArrays(GL_TRIANGLES,0,6);
        glDeleteBuffers(1,&vb);glDeleteVertexArrays(1,&va);
        cx+=pw;
    }
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(){
    if(!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT,GLFW_TRUE);
#endif
    GLFWwindow*window=glfwCreateWindow(gWinW,gWinH,"期末大作业：交互式粒子动画特效 —— 董浩 22651235",nullptr,nullptr);
    if(!window){glfwTerminate();return -1;}
    glfwMakeContextCurrent(window);
    if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)){std::fprintf(stderr,"GLAD 加载失败\n");return -1;}
    glfwSetKeyCallback(window,keyCallback);
    glfwSetCursorPosCallback(window,cursorCallback);
    glfwSetScrollCallback(window,scrollCallback);
    glfwSetMouseButtonCallback(window,[](GLFWwindow*w,int btn,int action,int mods){
        mouseButtonCallback(w,btn,action,mods);
        if(btn==GLFW_MOUSE_BUTTON_LEFT && action==GLFW_PRESS) clickBurst(w);
    });

    gParticles.resize(MAX_PARTICLES);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);          // 加法混合 → 辉光
    glDepthMask(GL_FALSE);                     // 粒子不写深度

    GLuint pProg=createProgram(P_VS,P_FS);
    GLuint gProg=createProgram(G_VS,G_FS);
    GLuint tProg=createProgram(T_VS,T_FS);
    gFontTex=loadFontAtlas();

    GLint puView=glGetUniformLocation(pProg,"uView"),puProj=glGetUniformLocation(pProg,"uProj");
    GLint puScale=glGetUniformLocation(pProg,"uPointScale");
    GLint guView=glGetUniformLocation(gProg,"uView"),guProj=glGetUniformLocation(gProg,"uProj");

    // 粒子 VAO/VBO
    glGenVertexArrays(1,&gVao);glGenBuffers(1,&gVbo);
    glBindVertexArray(gVao);glBindBuffer(GL_ARRAY_BUFFER,gVbo);
    gVertexData.reserve(MAX_PARTICLES*8);
    glBufferData(GL_ARRAY_BUFFER,MAX_PARTICLES*8*sizeof(float),nullptr,GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,8*sizeof(float),(void*)0);
    glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,8*sizeof(float),(void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2);glVertexAttribPointer(2,1,GL_FLOAT,GL_FALSE,8*sizeof(float),(void*)(6*sizeof(float)));
    glEnableVertexAttribArray(3);glVertexAttribPointer(3,1,GL_FLOAT,GL_FALSE,8*sizeof(float),(void*)(7*sizeof(float)));
    glBindVertexArray(0);

    // 网格
    std::vector<float> gridVerts;
    for(int i=-12;i<=12;++i){
        float v=i*1.0f;
        gridVerts.insert(gridVerts.end(),{v,-1.55f,-12.0f, v,-1.55f,12.0f});
        gridVerts.insert(gridVerts.end(),{-12.0f,-1.55f,v, 12.0f,-1.55f,v});
    }
    GLuint gridVao,gridVbo;glGenVertexArrays(1,&gridVao);glGenBuffers(1,&gridVbo);
    glBindVertexArray(gridVao);glBindBuffer(GL_ARRAY_BUFFER,gridVbo);
    glBufferData(GL_ARRAY_BUFFER,gridVerts.size()*sizeof(float),gridVerts.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,3*sizeof(float),(void*)0);
    glBindVertexArray(0);

    std::printf("=== 操作说明 ===\n1/2/3/4 切换特效 | 空格 暂停 | A 自动旋转 | G 重力开关 | R 重置\n左键拖拽旋转 | 滚轮缩放 | 左键点击发射爆炸 | ↑↓ 粒子大小 | ←→ 发射速率 | ESC 退出\n");

    double lastTime=glfwGetTime();
    while(!glfwWindowShouldClose(window)){
        double now=glfwGetTime();float dt=(float)(now-lastTime);lastTime=now;
        if(dt>0.05f)dt=0.05f;
        glfwPollEvents();
        if(gAutoRotate && !gDragging) gYaw+=dt*0.15f;
        if(!gPaused) updateParticles(dt);

        Vec3 eye(gDist*std::cos(gPitch)*std::sin(gYaw),gDist*std::sin(gPitch),gDist*std::cos(gPitch)*std::cos(gYaw));
        Mat4 view=Mat4::lookAt(eye,Vec3(0,0,0),Vec3(0,1,0));
        Mat4 proj=Mat4::perspective(45.0f*3.14159265f/180.0f,(float)gWinW/gWinH,0.1f,100.0f);

        glClearColor(0.02f,0.025f,0.05f,1.0f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);

        // 网格（关闭加法混合，正常绘制）
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(gProg);
        glUniformMatrix4fv(guView,1,GL_FALSE,&view.m[0]);
        glUniformMatrix4fv(guProj,1,GL_FALSE,&proj.m[0]);
        glBindVertexArray(gridVao);glDrawArrays(GL_LINES,0,(int)gridVerts.size()/3);

        // 粒子（加法混合）
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        gVertexData.clear();
        for(size_t i=0;i<gCount;++i){
            Particle&p=gParticles[i];
            float lifeT=p.life/p.maxLife;
            gVertexData.insert(gVertexData.end(),{p.pos.x,p.pos.y,p.pos.z,p.color.x,p.color.y,p.color.z,p.size,lifeT});
        }
        glUseProgram(pProg);
        glUniformMatrix4fv(puView,1,GL_FALSE,&view.m[0]);
        glUniformMatrix4fv(puProj,1,GL_FALSE,&proj.m[0]);
        glUniform1f(puScale,gWinH*0.5f*gSize);
        glBindVertexArray(gVao);
        glBindBuffer(GL_ARRAY_BUFFER,gVbo);
        glBufferSubData(GL_ARRAY_BUFFER,0,gVertexData.size()*sizeof(float),gVertexData.data());
        glDrawArrays(GL_POINTS,0,(int)gCount);
        glBindVertexArray(0);

        // HUD
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        Mat4 ortho(false);
        ortho.m[0]=2.0f/gWinW;ortho.m[5]=-2.0f/gWinH;ortho.m[10]=-1;ortho.m[12]=-1;ortho.m[13]=1;ortho.m[15]=1;
        float fs=18.0f;
        const char*names[]={"Fountain","Explosion","Vortex","Galaxy"};
        char l1[128],l2[128],l3[128];
        std::snprintf(l1,sizeof(l1),"Particle FX - %s (1/2/3/4 switch)",names[(int)gEmitter]);
        std::snprintf(l2,sizeof(l2),"Particles: %d | Gravity: %s | %s",gAlive,gGravity>0.1f?"ON":"OFF",gPaused?"PAUSED":"RUNNING");
        std::snprintf(l3,sizeof(l3),"Drag rotate | Wheel zoom | Click burst | Up/Down size | Left/Right rate | A auto | R reset");
        drawText(tProg,gFontTex,ortho,18,20,fs,l1,Vec3(1.0f,0.75f,0.35f));
        drawText(tProg,gFontTex,ortho,18,46,fs,l2,Vec3(0.5f,0.85f,1.0f));
        drawText(tProg,gFontTex,ortho,18,72,fs,l3,Vec3(0.7f,0.75f,0.85f));

        glfwSwapBuffers(window);
    }

    glDeleteVertexArrays(1,&gVao);glDeleteBuffers(1,&gVbo);
    glDeleteVertexArrays(1,&gridVao);glDeleteBuffers(1,&gridVbo);
    glDeleteTextures(1,&gFontTex);
    glfwTerminate();
    return 0;
}
