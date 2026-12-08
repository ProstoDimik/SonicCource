#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <cstddef>
#include <string>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <algorithm>
using namespace glm;

constexpr float PI = 3.14159265f;
struct V {
    vec3 p, n;
    vec2 uv;
};
struct Mesh {
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;
    void upload(const std::vector<V>& v, const std::vector<unsigned>& i) {
        count = (GLsizei)i.size();
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, v.size()*sizeof(V), v.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, i.size()*sizeof(unsigned), i.data(), GL_STATIC_DRAW);
        for(int k = 0; k<3; k++) {
            glEnableVertexAttribArray(k);
            glVertexAttribPointer(k, k == 2 ? 2:3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)(k == 0 ? offsetof(V, p):k == 1 ? offsetof(V, n):offsetof(V, uv)));
        }
    }
    void draw() {
        glBindVertexArray(vao);
        glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
    }
    void clear() {
        glDeleteBuffers(1, &ebo);
        glDeleteBuffers(1, &vbo);
        glDeleteVertexArrays(1, &vao);
    }
};
Mesh sphere, cylinder, cone, torus, box, panel;
GLuint prog, tex;
bool mip = true, wire = false, useOrtho = false, light = true;
float cameraYaw = 0, cameraPitch = .25f, dist = 9;
vec3 pos(0);
float facing = 0, phase = 0, jump = 0, vel = 0;
bool moving = false;
// Optional rendering effects, independently switchable for demonstration.
bool shadowsEnabled = true, mirrorEnabled = true;
constexpr float mirrorZ = -5.7f;
int renderPass = 0; // 0: normal, 1: projected shadow, 2: reflection, 3: flat surface

double mx, my;
bool dragging = false;
mat4 T(vec3 p) {
    return translate(mat4(1), p);
}
mat4 S(vec3 p) {
    return scale(mat4(1), p);
}
mat4 R(float a, vec3 p) {
    return rotate(mat4(1), a, p);
}
// Procedural mesh generation: sphere, cylinder, cone and torus.
void surface(Mesh& m, int kind) {
    std::vector<V> v;
    std::vector<unsigned> idx;
    int N = 32, M = 24;
    for(int j = 0; j <= M; j++)for(int i = 0; i <= N; i++) {
        float u = float(i)/N, w = float(j)/M, a = u*2*PI, b = w*PI;
        vec3 p, n;
        if(kind == 0) {
            n = vec3(sin(b)*cos(a), cos(b), sin(b)*sin(a));
            p = n;
        } else if(kind == 3) {
            b = w*2*PI;
            n = vec3(cos(a)*cos(b), sin(b), sin(a)*cos(b));
            p = vec3(cos(a)*(1+.23f*cos(b)), .23f*sin(b), sin(a)*(1+.23f*cos(b)));
        } else {
            float r = kind == 2 ? 1-w:1;
            p = vec3(r*cos(a), w-.5f, r*sin(a));
            n = normalize(vec3(cos(a), kind == 2 ? 1.f:0.f, sin(a)));
        }
        v.push_back({p, n, {u, w}});
    }
    for(int j = 0; j<M; j++)for(int i = 0; i<N; i++) {
        unsigned a = j*(N+1)+i, b = a+N+1;
        idx.insert(idx.end(), {a, b, a+1, a+1, b, b+1});
    }
    if(kind == 1 || kind == 2)for(int end = 0; end<2; end++) {
        if(kind == 2 && end == 1)continue;
        unsigned c = v.size();
        float y = end ? .5f:-.5f;
        v.push_back({{0, y, 0}, {0, end ? 1.f:-1.f, 0}, {.5f, .5f}});
        for(int i = 0; i <= N; i++) {
            float a = 2*PI*i/N;
            v.push_back({{cos(a), y, sin(a)}, {0, end ? 1.f:-1.f, 0}, {.5f+.5f*cos(a), .5f+.5f*sin(a)}});
            if(i)idx.insert(idx.end(), {c, c+(unsigned)i, c+(unsigned)i+1});
        }
    }
    m.upload(v, idx);
}
// Indexed cube geometry for the platform and details.
void cube() {
    std::vector<V> v;
    std::vector<unsigned> i;
    for(int a = 0; a<3; a++)for(int s:{-1, 1}) {
        vec3 n(0), u(0), w(0);
        n[a] = s;
        u[(a+1)%3] = 1;
        w[(a+2)%3] = 1;
        unsigned k = v.size();
        for(vec2 q:{vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 1)})v.push_back({n*.5f+u*(q.x-.5f)+w*(q.y-.5f), n, q});
        i.insert(i.end(), {k, k+1, k+2, k, k+2, k+3});
    }
    box.upload(v, i);
}
// Compile a GLSL shader and report errors.
GLuint shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if(!ok) {
        char log[4096];
        glGetShaderInfoLog(s, 4096, nullptr, log);
        throw std::runtime_error(log);
    }
    return s;
}
// Initialize shaders, meshes and ground texture.
void init() {
    const char* vs = R"(#version 400 core
layout(location = 0) in vec3 p;
layout(location = 1) in vec3 n;
layout(location = 2) in vec2 uv;
uniform mat4 model, view, projection;
uniform int renderPass;
uniform float mirrorZ;
out vec3 P, N;
out vec2 U;
// Initialize the window and run the rendering loop.
void main() {
    vec4 q = model*vec4(p, 1);
    P = q.xyz;
    N = mat3(transpose(inverse(model)))*n;
    U = uv;
    // Project along rays from the same point light used by the fragment shader.
    if(renderPass == 1) {
        vec3 lamp = vec3(-4, 8, 5);
        float k = (0.012-lamp.y)/(q.y-lamp.y);
        q.xyz = lamp + k*(q.xyz-lamp);
    } else if(renderPass == 2) {
        q.z = 2.0*mirrorZ-q.z;
    }
    gl_Position = projection*view*q;
}
)";
    const char* fs = R"(#version 400 core
in vec3 P, N;
in vec2 U;
out vec4 color;
uniform vec3 tint, eye;
uniform sampler2D image;
uniform bool textured, lighting;
uniform vec2 repeatUV;
uniform int renderPass;
uniform float mirrorZ;
uniform float flatAlpha;
// Initialize the window and run the rendering loop.
void main() {
    if(renderPass == 1) { color = vec4(0.025, 0.035, 0.06, 0.40); return; }
    if(renderPass == 3) { color = vec4(tint, flatAlpha); return; }
    if(renderPass == 2 && P.z < mirrorZ) discard;
    vec3 base = tint;
    if(textured)base *= texture(image, U*repeatUV).rgb;
    vec3 reflectedEye = eye;
    if(renderPass == 2) reflectedEye.z = 2.0*mirrorZ-eye.z;
    vec3 n = normalize(N), l = normalize(vec3(-4, 8, 5)-P), v = normalize(reflectedEye-P);
    float d = max(dot(n, l), 0), s = pow(max(dot(reflect(-l, n), v), 0), 32);
    color = vec4(lighting ? base*(.32+.68*d)+vec3(.22*s):base, 1);
}
)";
    GLuint a = shader(GL_VERTEX_SHADER, vs), b = shader(GL_FRAGMENT_SHADER, fs);
    prog = glCreateProgram();
    glAttachShader(prog, a);
    glAttachShader(prog, b);
    glLinkProgram(prog);
    GLint ok;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if(!ok)throw std::runtime_error("Shader link failed");
    glDeleteShader(a);
    glDeleteShader(b);
    surface(sphere, 0);
    surface(cylinder, 1);
    surface(cone, 2);
    surface(torus, 3);
    cube();
    panel.upload({{{-.5f,-.5f,0},{0,0,1},{0,0}},{{.5f,-.5f,0},{0,0,1},{1,0}},{{.5f,.5f,0},{0,0,1},{1,1}},{{-.5f,.5f,0},{0,0,1},{0,1}}}, {0,1,2,0,2,3});
    std::ifstream f(std::string(ASSET_DIR)+"/ground.ppm", std::ios::binary);
    std::string magic;
    int w, h, maxv;
    f>>magic>>w>>h>>maxv;
    f.get();
    if(!f || magic != "P6" || w <= 0 || h <= 0 || maxv != 255)throw std::runtime_error("Invalid ground texture");
    std::vector<unsigned char> data(w*h*3);
    f.read((char*)data.data(), data.size());
    if(!f)throw std::runtime_error("Texture read failed");
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, data.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}
GLint loc(const char* s) {
    return glGetUniformLocation(prog, s);
}
void matrix(const char* s, mat4 m) {
    glUniformMatrix4fv(loc(s), 1, GL_FALSE, value_ptr(m));
}
void draw(Mesh& mesh, mat4 m, vec3 c, bool texture = false, vec2 repeat = vec2(1)) {
    matrix("model", m);
    glUniform3fv(loc("tint"), 1, value_ptr(c));
    glUniform1i(loc("textured"), texture);
    glUniform2fv(loc("repeatUV"), 1, value_ptr(repeat));
    mesh.draw();
}
vec3 blue(.025, .12, .85), skin(1, .68, .32), white(.96), red(.9, .035, .035), black(.025), gold(1, .72, .05);
void ball(mat4 m, vec3 p, vec3 size, vec3 c) {
    draw(sphere, m*T(p)*S(size), c);
}
void rod(mat4 m, vec3 a, vec3 b, float r, vec3 c, Mesh& mesh) {
    vec3 d = b-a;
    float len = length(d);
    vec3 y = normalize(d), x = normalize(cross(abs(y.z)>.95f ? vec3(1, 0, 0):vec3(0, 0, 1), y)), z = cross(x, y);
    mat4 basis(1);
    basis[0] = vec4(x, 0);
    basis[1] = vec4(y, 0);
    basis[2] = vec4(z, 0);
    draw(mesh, m*T((a+b)*.5f)*basis*S({r, len, r}), c);
}
// Hierarchical character model and limb animation.
void sonic() {
    mat4 root = T(pos+vec3(0, jump, 0))*R(facing, {0, 1, 0});
    ball(root, {0, 1.35, 0}, {.38, .55, .3}, blue);
    ball(root, {0, 1.35, .25}, {.25, .36, .10}, skin);
    mat4 h = root*T({0, 2.13, 0});
    ball(h, {0, 0, 0}, {.62, .65, .56}, blue);
    for(int s:{-1, 1}) {
        rod(h, {s*.38f, .37f, 0}, {s*.53f, .78f, -.04f}, .23, blue, cone);
        rod(h, {s*.39f, .42f, .13f}, {s*.51f, .69f, .12f}, .13, skin, cone);
        for(int k = 0; k<3; k++)rod(h, {s*(.24f+.10f*k), .26f-.26f*k, -.23f}, {s*(.43f+.13f*k), .28f-.40f*k, -.96f}, .31, blue, cone);
        ball(h, {s*.23f, .04, .45}, {.22, .35, .15}, white);
        ball(h, {s*.15f, .0, .58}, {.075, .20, .045}, {.05, .65, .16});
        ball(h, {s*.15f, .0, .615}, {.036, .14, .026}, black);
        ball(h, {s*.20f, -.25, .46}, {.32, .19, .20}, skin);
    }
    ball(h, {0, -.17, .69}, {.105, .075, .13}, black);
    rod(h, {0, .42, -.22}, {0, .50, -1.02}, .34, blue, cone);
    for(int s:{-1, 1}) {
        float a = sin(phase)*.7f*s;
        mat4 arm = root*T({s*.34f, 1.65, 0})*R(-a, {1, 0, 0})*R(s*.28f, {0, 0, 1});
        rod(arm, {0, 0, 0}, {0, -.30, 0}, .075, skin, cylinder);
        ball(arm, {0, -.30, 0}, {.08, .08, .08}, skin);
        rod(arm, {0, -.30, 0}, {0, -.57, .04}, .07, skin, cylinder);
        ball(arm, {0, -.57, .04}, {.13, .09, .13}, white);
        ball(arm, {0, -.72, .05}, {.16, .19, .13}, white);
        ball(arm, {-s*.12f, -.68, .13}, {.075, .12, .075}, white);
        mat4 leg = root*T({s*.18f, 1.0, 0})*R(a, {1, 0, 0});
        rod(leg, {0, 0, 0}, {0, -.36, 0}, .09, blue, cylinder);
        ball(leg, {0, -.36, 0}, {.09, .09, .09}, blue);
        rod(leg, {0, -.36, 0}, {0, -.72, 0}, .085, blue, cylinder);
        ball(leg, {0, -.73, 0}, {.16, .11, .15}, white);
        ball(leg, {0, -.87, .13}, {.19, .15, .34}, red);
        ball(leg, {0, -.95, .13}, {.20, .055, .35}, white);
        draw(box, leg*T({0, -.82, .12})*S({.34, .12, .12}), white);
        draw(box, leg*T({s*.18f, -.82, .12})*S({.045, .13, .14}), gold);
    }
}
// Draw the platform, animated rings, spring and character.
void objects(float t) {
    for(int k = 0; k<5; k++) {
        mat4 r = T({-4.f+2*k, 1.1f, -2.5f})*R(t*1.6f+k*.3f, {0, 1, 0})*R(PI/2, {1, 0, 0});
        draw(torus, r*S(vec3(.34)), gold);
        draw(torus, r*T({0, .035, 0})*S(vec3(.29)), vec3(1, .86, .3));
    }
    mat4 p = T({3, 0, 2});
    float h = .45f+.12f*sin(t*4);
    draw(cylinder, p*T({0, .08, 0})*S({.48, .16, .48}), red);
    for(int i = 0; i<60; i++) {
        float a = i*PI/10, b = (i+1)*PI/10;
        rod(p, {.27f*cos(a), .16f+h*i/60, .27f*sin(a)}, {.27f*cos(b), .16f+h*(i+1)/60, .27f*sin(b)}, .045, white, cylinder);
    }
    draw(cylinder, p*T({0, .23f+h, 0})*S({.43, .14, .43}), red);
    draw(cylinder, p*T({0, .31f+h, 0})*S({.32, .035, .32}), gold);
    sonic();
}
// The mirror is a thin panel, with a frame drawn as ordinary geometry.
mat4 mirrorPanel() {
    return T({0, 1.65f, mirrorZ})*S({6.0f, 3.2f, .002f});
}
void pass(int mode, float alpha = 1.f) {
    renderPass = mode;
    glUniform1i(loc("renderPass"), mode);
    glUniform1f(loc("mirrorZ"), mirrorZ);
    glUniform1f(loc("flatAlpha"), alpha);
}
void scene(float t, vec3 eye) {
    pass(0);
    // Stencil bit 0 marks the visible platform. Shadows may only affect it.
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0x01);
    glStencilFunc(GL_ALWAYS, 1, 0x01);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    draw(box, T({0, -.25, 0})*S({16, .5, 12}), vec3(1), true, {4, 3});
    glStencilMask(0);
    glDisable(GL_STENCIL_TEST);

    if(shadowsEnabled && light && !wire) {
        // Clear bit 0 on the first successful shadow fragment: overlapping
        // body parts cannot darken the same pixel repeatedly.
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0x01);
        glStencilFunc(GL_EQUAL, 1, 0x01);
        glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        pass(1);
        objects(t);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_STENCIL_TEST);
        pass(0);
    }

    if(mirrorEnabled) {
        // A single-sided mirror; the back is an opaque panel.
        if(eye.z > mirrorZ && !wire) {
            glEnable(GL_STENCIL_TEST);
            glStencilMask(0x02);
            glStencilFunc(GL_ALWAYS, 2, 0x02);
            glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
            glDepthMask(GL_FALSE);
            pass(3);
            draw(panel, mirrorPanel(), vec3(.20f, .31f, .40f));
            glStencilMask(0);
            glStencilFunc(GL_EQUAL, 2, 0x02);
            glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
            glDepthMask(GL_TRUE);
            // Reflected geometry is behind the mirror plane and restricted
            // to its visible stencil area. The original objects are unchanged.
            pass(2);
            objects(t);
            // Seal the mirror depth and add a subtle blue glass tint.
            glDepthFunc(GL_ALWAYS);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            pass(3, .16f);
            draw(panel, mirrorPanel(), vec3(.55f, .75f, .88f));
            glDisable(GL_BLEND);
            glDepthFunc(GL_LESS);
            glDisable(GL_STENCIL_TEST);
        } else {
            pass(0);
            draw(panel, mirrorPanel(), vec3(.20f, .24f, .30f));
        }
        pass(0);
        vec3 frame(.23f, .26f, .30f);
        for(int side : {-1, 1}) {
            draw(box, T({side*3.06f, 1.65f, mirrorZ})*S({.12f, 3.44f, .16f}), frame);
            draw(box, T({0, 1.65f+side*1.66f, mirrorZ})*S({6.24f, .12f, .16f}), frame);
        }
    }
    pass(0);
    objects(t);
    glStencilMask(0xFF);
}
// Handle discrete keyboard actions.
void key(GLFWwindow* w, int k, int, int action, int) {
    if(action != GLFW_PRESS)return;
    if(k == GLFW_KEY_ESCAPE)glfwSetWindowShouldClose(w, 1);
    if(k == GLFW_KEY_M)mip = !mip;
    if(k == GLFW_KEY_H)shadowsEnabled = !shadowsEnabled;
    if(k == GLFW_KEY_V)mirrorEnabled = !mirrorEnabled;
    if(k == GLFW_KEY_F)wire = !wire;
    if(k == GLFW_KEY_P)useOrtho = !useOrtho;
    if(k == GLFW_KEY_L)light = !light;
    if(k == GLFW_KEY_SPACE && jump <= 0)vel = 5;
    if(k == GLFW_KEY_R) {
        pos = vec3(0);
        jump = vel = phase = facing = cameraYaw = 0;
        cameraPitch = .25;
        dist = 9;
        mip = light = true;
        shadowsEnabled = mirrorEnabled = true;
        wire = useOrtho = false;
    }
}
// Initialize the window and run the rendering loop.
int main() {
    if(!glfwInit())return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_STENCIL_BITS, 8);
    GLFWwindow* w = glfwCreateWindow(1100, 760, "Sonic Course", nullptr, nullptr);
    if(!w) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(w);
    glewExperimental = GL_TRUE;
    if(glewInit() != GLEW_OK) {
        glfwTerminate();
        return 1;
    }
    try {
        init();
        glEnable(GL_DEPTH_TEST);
        glfwSwapInterval(1);
        glfwSetKeyCallback(w, key);
        glfwSetScrollCallback(w, [](GLFWwindow*, double, double y) {
            dist = std::clamp(dist-float(y), 3.f, 18.f);
        });
        double last = glfwGetTime();
        while(!glfwWindowShouldClose(w)) {
            glfwPollEvents();
            double now = glfwGetTime();
            float dt = std::min(float(now-last), .05f);
            last = now;
            vec3 d(0);
            auto down = [&](int k) {
                return glfwGetKey(w, k) == GLFW_PRESS;
            };
            if(down(GLFW_KEY_W))d.z -= 1;
            if(down(GLFW_KEY_S))d.z += 1;
            if(down(GLFW_KEY_A))d.x -= 1;
            if(down(GLFW_KEY_D))d.x += 1;
            moving = length(d)>0;
            if(moving) {
                d = normalize(d);
                float speed = down(GLFW_KEY_LEFT_SHIFT) ? 5:2.5;
                pos += d*speed*dt;
                pos.x = std::clamp(pos.x, -7.f, 7.f);
                pos.z = std::clamp(pos.z, -5.f, 5.f);
                facing = atan2(d.x, d.z);
                phase += dt*speed*4;
            } else phase = 0;
            if(jump>0 || vel>0) {
                jump += vel*dt;
                vel -= 10*dt;
                if(jump<0) {
                    jump = vel = 0;
                }
            }
            double x, y;
            glfwGetCursorPos(w, &x, &y);
            bool drag = glfwGetMouseButton(w, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
            if(drag && dragging) {
                cameraYaw -= float(x-mx)*.008f;
                cameraPitch = std::clamp(cameraPitch+float(y-my)*.006f, -.1f, 1.3f);
            }
            mx = x;
            my = y;
            dragging = drag;
            int ww, hh;
            glfwGetFramebufferSize(w, &ww, &hh);
            if(!ww || !hh)continue;
            glViewport(0, 0, ww, hh);
            glClearColor(.37, .70, .96, 1);
            glStencilMask(0xFF);
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
            glPolygonMode(GL_FRONT_AND_BACK, wire ? GL_LINE:GL_FILL);
            glUseProgram(prog);
            vec3 target = pos+vec3(0, 1.2, 0), eye = target+dist*vec3(sin(cameraYaw)*cos(cameraPitch), sin(cameraPitch), cos(cameraYaw)*cos(cameraPitch));
            matrix("view", lookAt(eye, target, {0, 1, 0}));
            float aspect = float(ww)/hh;
            matrix("projection", useOrtho ? glm::ortho(-dist*.5f*aspect, dist*.5f*aspect, -dist*.5f, dist*.5f, .1f, 100.f):perspective(radians(45.f), aspect, .1f, 100.f));
            glUniform3fv(loc("eye"), 1, value_ptr(eye));
            glUniform1i(loc("lighting"), light);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, tex);
            glUniform1i(loc("image"), 0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_NEAREST:GL_LINEAR);
            scene(float(now), eye);
            std::string title = std::string("Sonic | Mipmap ")+(mip ? "ON" : "OFF")+
                " | H Shadows "+(shadowsEnabled ? "ON" : "OFF")+
                " | V Mirror "+(mirrorEnabled ? "ON" : "OFF")+" | WASD Shift Space RMB F P L M R";
            glfwSetWindowTitle(w, title.c_str());
            glfwSwapBuffers(w);
        }
        for(Mesh* m:{&sphere, &cylinder, &cone, &torus, &box, &panel})m->clear();
        glDeleteTextures(1, &tex);
        glDeleteProgram(prog);
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        glfwTerminate();
        return 1;
    }
    glfwDestroyWindow(w);
    glfwTerminate();
}
