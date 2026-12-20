// ============================================================================
// 复杂三维模型显示 —— 作业三
// 功能：
//   1) 解析 OBJ 模型（支持 v / vn / vt / f，含负索引与多边形三角化），
//      内建茶壶(6千面)与斯坦福兔子(近7万面)两个复杂模型；
//   2) Blinn-Phong 着色器 + 3 个可独立开关的点光源（暖/冷/背光），
//      光源位置以小球可视化，可绕模型公转；
//   3) 两种视点浏览：轨道相机（以模型为中心：旋转/平移/缩放）
//      与漫游相机（以视点为中心：WASD 移动 + 拖拽转向 + Q/E 升降）。
// 依赖：GLFW + GLAD（均随项目提供），无第三方模型库。
// ============================================================================
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <algorithm>

// ---------------------------------------------------------------------------
// 向量 / 矩阵（列主序，OpenGL 约定）
// ---------------------------------------------------------------------------
struct Vec3 {
    float x, y, z;
    Vec3(float x_ = 0, float y_ = 0, float z_ = 0) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return Vec3(x+o.x, y+o.y, z+o.z); }
    Vec3 operator-(const Vec3& o) const { return Vec3(x-o.x, y-o.y, z-o.z); }
    Vec3 operator*(float s) const { return Vec3(x*s, y*s, z*s); }
};
static Vec3 cross(const Vec3& a, const Vec3& b) {
    return Vec3(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x);
}
static float dot(const Vec3& a, const Vec3& b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static Vec3 normalize(Vec3 v) {
    float len = std::sqrt(dot(v, v));
    return len > 1e-6f ? v * (1.0f/len) : Vec3();
}

struct Mat4 {
    float m[16];
    explicit Mat4(bool identity = true) {
        for (int i=0;i<16;++i) m[i]=0;
        if (identity) { m[0]=m[5]=m[10]=m[15]=1; }
    }
    static Mat4 multiply(const Mat4& a, const Mat4& b) {
        Mat4 r(false);
        for (int c=0;c<4;++c) for (int row=0;row<4;++row) {
            float s=0; for (int k=0;k<4;++k) s+=a.m[k*4+row]*b.m[c*4+k];
            r.m[c*4+row]=s;
        }
        return r;
    }
    static Mat4 perspective(float fovy, float aspect, float nearZ, float farZ) {
        float f=1.0f/std::tan(fovy*0.5f); Mat4 r(false);
        r.m[0]=f/aspect; r.m[5]=f;
        r.m[10]=(farZ+nearZ)/(nearZ-farZ); r.m[11]=-1;
        r.m[14]=(2*farZ*nearZ)/(nearZ-farZ);
        return r;
    }
    static Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
        Vec3 f=normalize(center-eye), s=normalize(cross(f,up)), u=cross(s,f);
        Mat4 r;
        r.m[0]=s.x; r.m[4]=s.y; r.m[8]=s.z;  r.m[12]=-dot(s,eye);
        r.m[1]=u.x; r.m[5]=u.y; r.m[9]=u.z;  r.m[13]=-dot(u,eye);
        r.m[2]=-f.x;r.m[6]=-f.y;r.m[10]=-f.z;r.m[14]=dot(f,eye);
        return r;
    }
    static Mat4 translate(const Vec3& t) { Mat4 r; r.m[12]=t.x; r.m[13]=t.y; r.m[14]=t.z; return r; }
    static Mat4 rotateY(float a) { Mat4 r; float c=std::cos(a),s=std::sin(a); r.m[0]=c;r.m[2]=-s;r.m[8]=s;r.m[10]=c; return r; }
    static Mat4 rotateX(float a) { Mat4 r; float c=std::cos(a),s=std::sin(a); r.m[5]=c;r.m[6]=s;r.m[9]=-s;r.m[10]=c; return r; }
    static Mat4 scale(float s) { Mat4 r; r.m[0]=r.m[5]=r.m[10]=s; return r; }
};
static Mat4 operator*(const Mat4& a, const Mat4& b) { return Mat4::multiply(a,b); }

// ---------------------------------------------------------------------------
// OBJ 加载器：解析顶点/法线/纹理坐标/面，三角化并自动计算法线，归一化到 [-1,1]
// ---------------------------------------------------------------------------
struct Mesh {
    GLuint vao=0, vbo=0;
    int count=0;                 // 顶点数
    std::vector<float> verts;    // 交错：pos(3) + normal(3)
    void upload() {
        glGenVertexArrays(1,&vao); glGenBuffers(1,&vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER, verts.size()*sizeof(float), verts.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,6*sizeof(float),(void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,6*sizeof(float),(void*)(3*sizeof(float)));
        glBindVertexArray(0);
        count = (int)verts.size()/6;
    }
    void release() {
        if(vao) glDeleteVertexArrays(1,&vao);
        if(vbo) glDeleteBuffers(1,&vbo);
    }
};

static int parseIndex(const std::string& token) {
    // 取形如 "v/vt/vn" 的第一个分量，支持负数（相对索引）
    std::string first = token.substr(0, token.find('/'));
    int idx = std::atoi(first.c_str());
    return idx;
}

static bool loadOBJ(const std::string& path, Mesh& out, Vec3& outMin, Vec3& outMax) {
    std::ifstream file(path);
    if (!file.is_open()) { std::fprintf(stderr, "无法打开模型: %s\n", path.c_str()); return false; }

    std::vector<Vec3> positions, normals;
    std::vector<int> faceIdx;    // 三角化后的顶点索引序列（指向 positions）
    std::vector<Vec3> faceNrm;   // 每个三角面的法线

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0]=='#') continue;
        std::istringstream iss(line);
        std::string tag;
        iss >> tag;
        if (tag == "v") {
            float x,y,z; iss>>x>>y>>z; positions.push_back(Vec3(x,y,z));
        } else if (tag == "vn") {
            float x,y,z; iss>>x>>y>>z; normals.push_back(Vec3(x,y,z));
        } else if (tag == "f") {
            std::vector<std::string> toks;
            std::string t; while (iss>>t) toks.push_back(t);
            if (toks.size() < 3) continue;
            auto absIdx = [&](int i, size_t n)->int {
                if (i>0) return i-1;
                if (i<0) return (int)n + i;
                return -1;
            };
            // 扇形三角化： (v0,v1,v2),(v0,v2,v3),...
            int i0 = absIdx(parseIndex(toks[0]), positions.size());
            for (size_t k=1; k+1<toks.size(); ++k) {
                int i1 = absIdx(parseIndex(toks[k]),   positions.size());
                int i2 = absIdx(parseIndex(toks[k+1]), positions.size());
                if (i0<0||i1<0||i2<0) continue;
                faceIdx.push_back(i0); faceIdx.push_back(i1); faceIdx.push_back(i2);
            }
        }
    }
    if (positions.empty() || faceIdx.empty()) { std::fprintf(stderr,"模型为空或无法解析: %s\n",path.c_str()); return false; }

    // 计算每个三角面的法线（若模型自带 vn 且数量匹配，则优先用面法线；
    // 这里统一用面法线，保证平面着色下棱角分明，金属/硬质模型观感更好）
    for (size_t i=0;i<faceIdx.size();i+=3) {
        const Vec3& a = positions[faceIdx[i]];
        const Vec3& b = positions[faceIdx[i+1]];
        const Vec3& c = positions[faceIdx[i+2]];
        faceNrm.push_back(normalize(cross(b-a, c-a)));
    }

    // 包围盒 → 归一化：中心移到原点，最长边缩放到 2.0
    Vec3 mn=positions[0], mx=positions[0];
    for (const auto& p: positions) {
        mn.x=std::min(mn.x,p.x); mn.y=std::min(mn.y,p.y); mn.z=std::min(mn.z,p.z);
        mx.x=std::max(mx.x,p.x); mx.y=std::max(mx.y,p.y); mx.z=std::max(mx.z,p.z);
    }
    Vec3 center((mn.x+mx.x)*0.5f,(mn.y+mx.y)*0.5f,(mn.z+mx.z)*0.5f);
    float extent = std::max({mx.x-mn.x, mx.y-mn.y, mx.z-mn.z});
    float sc = extent > 1e-6f ? 2.0f/extent : 1.0f;

    out.verts.clear();
    out.verts.reserve(faceIdx.size()*6);
    for (size_t i=0;i<faceIdx.size();++i) {
        const Vec3& p = positions[faceIdx[i]];
        const Vec3& n = faceNrm[i/3];
        out.verts.push_back((p.x-center.x)*sc);
        out.verts.push_back((p.y-center.y)*sc);
        out.verts.push_back((p.z-center.z)*sc);
        out.verts.push_back(n.x); out.verts.push_back(n.y); out.verts.push_back(n.z);
    }
    // 归一化后的包围盒（供漫游/相机参考）
    outMin = Vec3((mn.x-center.x)*sc,(mn.y-center.y)*sc,(mn.z-center.z)*sc);
    outMax = Vec3((mx.x-center.x)*sc,(mx.y-center.y)*sc,(mx.z-center.z)*sc);
    out.upload();
    std::printf("已加载 %s：%zu 顶点，%zu 三角面\n", path.c_str(), positions.size(), faceNrm.size());
    return true;
}

// ---------------------------------------------------------------------------
// 着色器
// ---------------------------------------------------------------------------
static GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s,1,&src,nullptr); glCompileShader(s);
    GLint ok=0; glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(!ok){ char log[1024]; glGetShaderInfoLog(s,1024,nullptr,log); std::fprintf(stderr,"着色器编译失败: %s\n",log); }
    return s;
}
static GLuint createProgram(const char* vs, const char* fs) {
    GLuint p = glCreateProgram();
    glAttachShader(p, compileShader(GL_VERTEX_SHADER,vs));
    glAttachShader(p, compileShader(GL_FRAGMENT_SHADER,fs));
    glLinkProgram(p);
    GLint ok=0; glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok){ char log[1024]; glGetProgramInfoLog(p,1024,nullptr,log); std::fprintf(stderr,"着色器链接失败: %s\n",log); }
    return p;
}

// 主光照着色器：Blinn-Phong，3 个可开关点光源
static const char* LIGHT_VS = R"(
#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
out vec3 vWorld; out vec3 vNormal;
uniform mat4 uModel, uView, uProj;
void main(){
    vec4 w = uModel * vec4(aPos,1.0);
    vWorld = w.xyz;
    vNormal = mat3(uModel) * aNormal;
    gl_Position = uProj * uView * w;
}
)";
static const char* LIGHT_FS = R"(
#version 330 core
in vec3 vWorld; in vec3 vNormal;
out vec4 FragColor;
uniform vec3 uLightPos[3];
uniform vec3 uLightColor[3];
uniform bool uLightOn[3];
uniform vec3 uEye;
uniform vec3 uBaseColor;
uniform float uShininess;
void main(){
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uEye - vWorld);
    vec3 col = uBaseColor * 0.16;                 // 环境光
    for(int i=0;i<3;i++){
        if(!uLightOn[i]) continue;
        vec3 Ld = uLightPos[i] - vWorld;
        float dist = length(Ld);
        vec3 L = Ld / dist;
        float atten = 1.0 / (1.0 + 0.02*dist*dist);
        float diff = max(dot(N,L), 0.0);
        vec3 H = normalize(L+V);
        float spec = pow(max(dot(N,H),0.0), uShininess);
        col += uLightColor[i] * atten * (uBaseColor*diff + vec3(spec)*0.55);
    }
    float rim = pow(1.0 - max(dot(N,V),0.0), 3.0);
    col += vec3(0.20,0.35,0.55) * rim * 0.35;      // 边缘光
    col = pow(col, vec3(1.0/2.2));                  // gamma
    FragColor = vec4(col,1.0);
}
)";

// 简单着色器：光源小球 / 网格线（纯色 + 可发光）
static const char* SIMPLE_VS = R"(
#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uModel, uView, uProj;
void main(){ gl_Position = uProj*uView*uModel*vec4(aPos,1.0); }
)";
static const char* SIMPLE_FS = R"(
#version 330 core
out vec4 FragColor;
uniform vec3 uColor;
void main(){ FragColor = vec4(uColor,1.0); }
)";

// HUD 文字着色器：用预生成的 ASCII 图集（16x8 格，每格 32x32）
static const char* TEXT_VS = R"(
#version 330 core
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUv;
out vec2 vUv;
uniform mat4 uOrtho;
void main(){ vUv=aUv; gl_Position=uOrtho*vec4(aPos,0.0,1.0); }
)";
static const char* TEXT_FS = R"(
#version 330 core
in vec2 vUv; out vec4 FragColor;
uniform sampler2D uTex; uniform vec3 uColor;
void main(){ float a=texture(uTex,vUv).a; FragColor=vec4(uColor,a); }
)";

// ---------------------------------------------------------------------------
// 程序化几何：单位球（光源小球）、网格线、全屏文字四边形
// ---------------------------------------------------------------------------
static Mesh makeSphere(int seg=16, int rings=10) {
    Mesh m;
    for(int y=0;y<rings;++y){
        float v0=(float)y/rings, v1=(float)(y+1)/rings;
        float p0=v0*3.14159265f, p1=v1*3.14159265f;
        for(int x=0;x<seg;++x){
            float u0=(float)x/seg*6.2831853f, u1=(float)(x+1)/seg*6.2831853f;
            auto P=[&](float p,float u){ return Vec3(std::sin(p)*std::cos(u),std::cos(p),std::sin(p)*std::sin(u)); };
            Vec3 a=P(p0,u0), b=P(p0,u1), c=P(p1,u1), d=P(p1,u0);
            auto tri=[&](Vec3 q1,Vec3 q2,Vec3 q3){ Vec3 n=normalize(cross(q2-q1,q3-q1)); for(auto q:{q1,q2,q3}){ m.verts.push_back(q.x);m.verts.push_back(q.y);m.verts.push_back(q.z);m.verts.push_back(n.x);m.verts.push_back(n.y);m.verts.push_back(n.z);} };
            tri(a,b,c); tri(a,c,d);
        }
    }
    m.upload(); return m;
}
static Mesh makeGrid(int half=8, float step=1.0f) {
    Mesh m;
    auto line=[&](Vec3 a,Vec3 b){
        for(auto q:{a,b}){ m.verts.push_back(q.x);m.verts.push_back(q.y);m.verts.push_back(q.z);m.verts.push_back(0);m.verts.push_back(1);m.verts.push_back(0); }
    };
    for(int i=-half;i<=half;++i){
        line(Vec3(i*step,-1.25f,-half*step), Vec3(i*step,-1.25f, half*step));
        line(Vec3(-half*step,-1.25f,i*step), Vec3( half*step,-1.25f,i*step));
    }
    m.upload(); return m;
}

// ---------------------------------------------------------------------------
// 全局状态
// ---------------------------------------------------------------------------
enum class CamMode { ORBIT, ROAM };
static CamMode gMode = CamMode::ORBIT;

// 轨道相机（以模型为中心）
static float gYaw=0.7f, gPitch=0.35f, gDist=4.6f;
static Vec3  gTarget(0,0,0);
// 漫游相机（以视点为中心）
static Vec3  gEye(0,0.4f,4.5f);
static float gRoamYaw=0.0f, gRoamPitch=0.0f;

static bool gLightOn[3]={true,true,true};
static bool gLightAnim=true;
static bool gWireframe=false;
static float gTime=0.0f;
static int  gModelIndex=0;

static bool gDragging=false;
static bool gRightDragging=false;
static double gLastX=0, gLastY=0;
static bool gKeys[512]={false};

static int gWinW=1280, gWinH=800;

// ---------------------------------------------------------------------------
// 回调
// ---------------------------------------------------------------------------
static void keyCallback(GLFWwindow* w, int key, int, int action, int) {
    if (action==GLFW_PRESS) gKeys[key]=true;
    if (action==GLFW_RELEASE) gKeys[key]=false;
    if (action!=GLFW_PRESS) return;
    switch(key){
        case GLFW_KEY_TAB: gMode = (gMode==CamMode::ORBIT)?CamMode::ROAM:CamMode::ORBIT; break;
        case GLFW_KEY_1: gModelIndex=0; break;
        case GLFW_KEY_2: gModelIndex=1; break;
        case GLFW_KEY_7: gLightOn[0]=!gLightOn[0]; break;
        case GLFW_KEY_8: gLightOn[1]=!gLightOn[1]; break;
        case GLFW_KEY_9: gLightOn[2]=!gLightOn[2]; break;
        case GLFW_KEY_L: gLightAnim=!gLightAnim; break;
        case GLFW_KEY_V: gWireframe=!gWireframe; break;
        case GLFW_KEY_R:
            gYaw=0.7f; gPitch=0.35f; gDist=4.6f; gTarget=Vec3(0,0,0);
            gEye=Vec3(0,0.4f,4.5f); gRoamYaw=0; gRoamPitch=0; break;
        case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(w,GLFW_TRUE); break;
    }
}
static void cursorCallback(GLFWwindow*, double x, double y) {
    if (!gDragging && !gRightDragging) { gLastX=x; gLastY=y; return; }
    float dx=(float)(x-gLastX), dy=(float)(y-gLastY);
    gLastX=x; gLastY=y;
    if (gMode==CamMode::ORBIT) {
        if (gDragging) {  // 左键：绕模型旋转
            gYaw   += dx*0.008f;
            gPitch -= dy*0.008f;
            gPitch  = std::max(-1.45f, std::min(1.45f, gPitch));
        } else if (gRightDragging) { // 右键：平移模型（改变观察中心）
            float s=gDist*0.0015f;
            gTarget = gTarget + Vec3(-dx*s, dy*s, 0);
        }
    } else {  // 漫游：拖拽转向
        if (gDragging) {
            gRoamYaw   -= dx*0.004f;
            gRoamPitch -= dy*0.004f;
            gRoamPitch  = std::max(-1.45f, std::min(1.45f, gRoamPitch));
        }
    }
}
static void mouseButtonCallback(GLFWwindow*, int button, int action, int) {
    if (button==GLFW_MOUSE_BUTTON_LEFT)  gDragging=(action==GLFW_PRESS);
    if (button==GLFW_MOUSE_BUTTON_RIGHT) gRightDragging=(action==GLFW_PRESS);
}
static void scrollCallback(GLFWwindow*, double, double y) {
    if (gMode==CamMode::ORBIT) {
        gDist -= (float)y*0.35f;
        gDist = std::max(2.0f, std::min(20.0f, gDist));
    } else {
        // 漫游模式下滚轮调整移动速度由键盘体现，这里缩放视野距离不变
        gEye = gEye + Vec3(0, (float)y*0.1f, 0);
    }
}

// ---------------------------------------------------------------------------
// HUD 文字渲染
// ---------------------------------------------------------------------------
static GLuint loadFontAtlas() {
    std::ifstream f("/workspace/model-viewer/assets/font_atlas.bin", std::ios::binary);
    if (!f.is_open()) f.open("assets/font_atlas.bin", std::ios::binary);
    std::vector<unsigned char> data(512*256*4, 0);
    if (f.is_open()) f.read((char*)data.data(), data.size());
    GLuint tex; glGenTextures(1,&tex); glBindTexture(GL_TEXTURE_2D,tex);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,512,256,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    return tex;
}
static void drawText(GLuint prog, GLuint atlas, const Mat4& ortho, float x, float y, float scale, const std::string& text, Vec3 color) {
    glUseProgram(prog);
    glBindTexture(GL_TEXTURE_2D,atlas);
    glUniformMatrix4fv(glGetUniformLocation(prog,"uOrtho"),1,GL_FALSE,&ortho.m[0]);
    glUniform3f(glGetUniformLocation(prog,"uColor"),color.x,color.y,color.z);
    glUniform1i(glGetUniformLocation(prog,"uTex"),0);
    const float cw=32.0f/512.0f, ch=32.0f/256.0f;
    float cx=x;
    for (char chx : text) {
        unsigned char c=(unsigned char)chx;
        if (c<32 || c>126) { cx+=scale*0.62f; continue; }
        int idx=c-32, col=idx%16, row=idx/16;
        // 注意：PIL 以 Y 向下绘制图集，纹理 V 向上，故 V 需翻转
        float u0=col*cw, u1=u0+cw, vTop=(row+1)*ch, vBot=row*ch;
        float px=cx, py=y, pw=scale*0.70f, ph=scale;
        // 屏幕上方(py) 对应图集行顶部 vTop；屏幕下方(py+ph) 对应 vBot
        float v[6][4] = {
            {px,py,u0,vBot},{px+pw,py,u1,vBot},{px+pw,py+ph,u1,vTop},
            {px,py,u0,vBot},{px+pw,py+ph,u1,vTop},{px,py+ph,u0,vTop}
        };
        // 用即时模式的顶点数组上传（每帧少量字符，开销可忽略）
        GLuint va,vb; glGenVertexArrays(1,&va); glGenBuffers(1,&vb);
        glBindVertexArray(va); glBindBuffer(GL_ARRAY_BUFFER,vb);
        glBufferData(GL_ARRAY_BUFFER,sizeof(v),v,GL_STREAM_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,4*sizeof(float),(void*)(2*sizeof(float)));
        glDrawArrays(GL_TRIANGLES,0,6);
        glDeleteBuffers(1,&vb); glDeleteVertexArrays(1,&va);
        cx += pw;
    }
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main() {
    if (!glfwInit()) { std::fprintf(stderr,"glfwInit 失败\n"); return -1; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT,GLFW_TRUE);
#endif
    GLFWwindow* window = glfwCreateWindow(gWinW,gWinH,"作业三：复杂三维模型显示 —— 董浩 22651235",nullptr,nullptr);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) { std::fprintf(stderr,"GLAD 加载失败\n"); return -1; }
    glfwSetKeyCallback(window,keyCallback);
    glfwSetCursorPosCallback(window,cursorCallback);
    glfwSetMouseButtonCallback(window,mouseButtonCallback);
    glfwSetScrollCallback(window,scrollCallback);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK);

    // 着色器程序
    GLuint lightProg  = createProgram(LIGHT_VS, LIGHT_FS);
    GLuint simpleProg = createProgram(SIMPLE_VS, SIMPLE_FS);
    GLuint textProg   = createProgram(TEXT_VS, TEXT_FS);
    GLuint atlas      = loadFontAtlas();

    // uniform 位置
    GLint uModel=glGetUniformLocation(lightProg,"uModel");
    GLint uView =glGetUniformLocation(lightProg,"uView");
    GLint uProj =glGetUniformLocation(lightProg,"uProj");
    GLint uEye  =glGetUniformLocation(lightProg,"uEye");
    GLint uBase =glGetUniformLocation(lightProg,"uBaseColor");
    GLint uShini=glGetUniformLocation(lightProg,"uShininess");
    GLint uLightPos=glGetUniformLocation(lightProg,"uLightPos[0]");
    GLint uLightCol=glGetUniformLocation(lightProg,"uLightColor[0]");
    GLint uLightOn =glGetUniformLocation(lightProg,"uLightOn[0]");
    GLint sModel=glGetUniformLocation(simpleProg,"uModel");
    GLint sView =glGetUniformLocation(simpleProg,"uView");
    GLint sProj =glGetUniformLocation(simpleProg,"uProj");
    GLint sColor=glGetUniformLocation(simpleProg,"uColor");

    // 模型
    Mesh model[2]; Vec3 bmin[2], bmax[2];
    if (!loadOBJ("assets/teapot.obj", model[0], bmin[0], bmax[0])) { std::fprintf(stderr,"茶壶加载失败\n"); return -1; }
    if (!loadOBJ("assets/bunny.obj",  model[1], bmin[1], bmax[1])) { std::fprintf(stderr,"兔子加载失败\n"); return -1; }

    Mesh sphere = makeSphere();
    Mesh grid   = makeGrid(8, 1.0f);

    Vec3 lightColor[3] = { Vec3(1.00f,0.93f,0.80f),  // 暖光
                           Vec3(0.55f,0.75f,1.00f),  // 冷光
                           Vec3(1.00f,0.55f,0.35f) };// 背光/轮廓

    std::printf("=== 操作说明 ===\n"
                "TAB 切换视点模式 | 1/2 切换模型 | 7/8/9 开关光源 | L 光源动画 | V 线框 | R 重置 | ESC 退出\n"
                "轨道模式：左键旋转 / 右键平移 / 滚轮缩放\n"
                "漫游模式：WASD 移动 / Q E 升降 / 左键拖拽转向\n");

    double lastTime = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        double now=glfwGetTime(); float dt=(float)(now-lastTime); lastTime=now;
        if (dt>0.1f) dt=0.1f;
        gTime += dt;
        glfwPollEvents();

        // 漫游：按 WASD/QE 移动视点（以视点为中心）
        if (gMode==CamMode::ROAM) {
            Vec3 fwd(std::sin(gRoamYaw),0,-std::cos(gRoamYaw));
            Vec3 right(std::cos(gRoamYaw),0,std::sin(gRoamYaw));
            float sp=3.0f*dt;
            if(gKeys[GLFW_KEY_W]) gEye=gEye+fwd*sp;
            if(gKeys[GLFW_KEY_S]) gEye=gEye-fwd*sp;
            if(gKeys[GLFW_KEY_A]) gEye=gEye-right*sp;
            if(gKeys[GLFW_KEY_D]) gEye=gEye+right*sp;
            if(gKeys[GLFW_KEY_E]) gEye=gEye+Vec3(0,sp,0);
            if(gKeys[GLFW_KEY_Q]) gEye=gEye-Vec3(0,sp,0);
        }

        // 计算 view / proj
        Mat4 view, proj;
        Vec3 eye, center, up(0,1,0);
        if (gMode==CamMode::ORBIT) {
            eye = gTarget + Vec3(gDist*std::cos(gPitch)*std::sin(gYaw),
                                 gDist*std::sin(gPitch),
                                 gDist*std::cos(gPitch)*std::cos(gYaw));
            center = gTarget;
        } else {
            eye = gEye;
            center = gEye + Vec3(std::sin(gRoamYaw)*std::cos(gRoamPitch),
                                 std::sin(gRoamPitch),
                                -std::cos(gRoamYaw)*std::cos(gRoamPitch));
        }
        view = Mat4::lookAt(eye,center,up);
        proj = Mat4::perspective(45.0f*3.14159265f/180.0f, (float)gWinW/gWinH, 0.1f, 100.0f);

        // 光源位置：绕模型公转
        Vec3 lightPos[3];
        float lt = gLightAnim ? gTime : 0.0f;
        lightPos[0] = Vec3( 3.2f*std::cos(lt*0.7f),        2.8f, 3.2f*std::sin(lt*0.7f));
        lightPos[1] = Vec3( 3.2f*std::cos(lt*0.7f+2.1f),   1.2f, 3.2f*std::sin(lt*0.7f+2.1f));
        lightPos[2] = Vec3( 3.2f*std::cos(lt*0.7f+4.2f),  -1.5f, 3.2f*std::sin(lt*0.7f+4.2f));

        // 清屏
        glClearColor(0.055f,0.065f,0.095f,1.0f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glDisable(GL_BLEND);

        // ---- 网格地面（以简单着色器绘制线框）----
        glUseProgram(simpleProg);
        glUniformMatrix4fv(sView,1,GL_FALSE,&view.m[0]);
        glUniformMatrix4fv(sProj,1,GL_FALSE,&proj.m[0]);
        Mat4 identity;
        glUniformMatrix4fv(sModel,1,GL_FALSE,&identity.m[0]);
        glUniform3f(sColor,0.16f,0.20f,0.28f);
        glBindVertexArray(grid.vao);
        glDrawArrays(GL_LINES,0,grid.count);

        // ---- 模型（多光源 Blinn-Phong）----
        glUseProgram(lightProg);
        glUniformMatrix4fv(uView,1,GL_FALSE,&view.m[0]);
        glUniformMatrix4fv(uProj,1,GL_FALSE,&proj.m[0]);
        glUniformMatrix4fv(uModel,1,GL_FALSE,&identity.m[0]);
        glUniform3f(uEye,eye.x,eye.y,eye.z);
        glUniform3fv(uLightPos,3,(float*)lightPos);
        glUniform3fv(uLightCol,3,(float*)lightColor);
        GLint lightOnI[3] = {gLightOn[0]?1:0, gLightOn[1]?1:0, gLightOn[2]?1:0};
        glUniform1iv(uLightOn,3,lightOnI);
        Vec3 base = (gModelIndex==0)?Vec3(0.78f,0.62f,0.30f):Vec3(0.62f,0.68f,0.75f);
        glUniform3f(uBase,base.x,base.y,base.z);
        glUniform1f(uShini,48.0f);
        if (gWireframe) glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
        glBindVertexArray(model[gModelIndex].vao);
        glDrawArrays(GL_TRIANGLES,0,model[gModelIndex].count);
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);

        // ---- 光源小球（可视化三个光源）----
        glUseProgram(simpleProg);
        glBindVertexArray(sphere.vao);
        for(int i=0;i<3;++i){
            if(!gLightOn[i]) continue;
            Mat4 m=Mat4::translate(lightPos[i])*Mat4::scale(0.10f);
            glUniformMatrix4fv(sModel,1,GL_FALSE,&m.m[0]);
            glUniform3f(sColor,lightColor[i].x,lightColor[i].y,lightColor[i].z);
            glDrawArrays(GL_TRIANGLES,0,sphere.count);
        }
        glBindVertexArray(0);

        // ---- HUD ----
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);   // 文字四边形需关闭背面剔除
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        Mat4 ortho(false);
        ortho.m[0]=2.0f/gWinW; ortho.m[5]=-2.0f/gWinH; ortho.m[10]=-1;
        ortho.m[12]=-1; ortho.m[13]=1; ortho.m[15]=1;
        float fs=18.0f;
        std::string mode = (gMode==CamMode::ORBIT)?"[TAB] View: ORBIT (model-centered)":"[TAB] View: ROAM (viewpoint-centered)";
        std::string mname = (gModelIndex==0)?"Teapot":"Stanford Bunny";
        char line2[128], line3[128], line4[128];
        std::snprintf(line2,sizeof(line2),"Model[%d]: %s | V: toggled by 1/2",gModelIndex+1,mname.c_str());
        std::snprintf(line3,sizeof(line3),"Lights: %d%d%d  [7/8/9] toggle  [L] animation",
                      gLightOn[0]?1:0,gLightOn[1]?1:0,gLightOn[2]?1:0);
        if(gMode==CamMode::ORBIT)
            std::snprintf(line4,sizeof(line4),"LMB rotate | RMB pan | Wheel zoom | [V] wireframe");
        else
            std::snprintf(line4,sizeof(line4),"WASD move | Q/E up-down | LMB drag look | [V] wireframe");
        drawText(textProg,atlas,ortho,18, 20,fs,mode,       Vec3(0.40f,0.80f,1.00f));
        drawText(textProg,atlas,ortho,18, 46,fs,line2,      Vec3(0.85f,0.88f,0.95f));
        drawText(textProg,atlas,ortho,18, 72,fs,line3,      Vec3(0.95f,0.82f,0.45f));
        drawText(textProg,atlas,ortho,18, 98,fs,line4,      Vec3(0.70f,0.78f,0.88f));
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);

        glfwSwapBuffers(window);
    }

    model[0].release(); model[1].release(); sphere.release(); grid.release();
    glDeleteTextures(1,&atlas);
    glfwTerminate();
    return 0;
}
