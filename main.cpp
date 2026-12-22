#define GLEW_STATIC
#define NOMINMAX
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include "Shader.hpp"
#include "Camera.hpp"
#include "Model3D.hpp"
#include <vector>
#include <iostream>
#include <random>
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <cstddef>
#include <fstream>

using glm::vec2; using glm::vec3; using glm::mat4;
const int SHADOW_SIZE=2048;
GLFWwindow* window=nullptr;
int width=1000,height=700,mode=3;
bool night=false,raining=false,fog=true,lamps=true,doorOpen=false,tour=false,firstMouse=true;
float yaw=-90.f,pitch=-5.f,doorAngle=0.f,sceneAngle=0.f,sceneScale=1.f,tourTime=0.f;
float lastX=0,lastY=0;
vec3 sceneOffset(0.f);
//	Pozitia initiala a camerei,Punctul initial spre care priveste,Directia verticala
gps::Camera camera(vec3(9,3.2f,19),vec3(9,3.2f,18),vec3(0,1,0));
gps::Shader sceneShader,depthShader,rainShader,skyShader;
//shadowTex= Textura in care salvam adancimea
GLuint shadowFBO=0,shadowTex=0,emptyVAO=0,rainVAO=0,rainVBO=0;
std::mt19937 rng(42);
float randomFloat(float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);}


// Modelele sunt incarcate din fisiere OBJ.
struct Tree { vec3 position; 
              float size; };
std::vector<Tree> trees;
struct Scene { gps::Model3D ground, door, tree, campfire; };
Scene* scene = nullptr;

std::string resourcePath(const char* name) {
    for (const char* prefix : {"", "ForestCabin/", "../../ForestCabin/"}) {
        std::string path = std::string(prefix) + name;
        if (std::ifstream(path).good()) return path;
    }
    throw std::runtime_error(std::string("Fisier lipsa: ") + name);
}
//amplasarea brazilor
void initScene() {
    //este functia din clasa Model3D care citeste modelul exportat din Blender.
    scene->ground.LoadModel(resourcePath("objects/scene.obj"));
    scene->door.LoadModel(resourcePath("objects/door.obj"));
    scene->campfire.LoadModel(resourcePath("objects/campfire.obj"));
    scene->tree.LoadModel(resourcePath("objects/tree.obj"));
    for (int i = 0; i < 160; i++) {
        float x = randomFloat(-29,29), z = randomFloat(-29,29);
        //Prima conditie evita amplasarea brazilor in zona cabanei si a aleii
        if (std::abs(x)<7 && z>-7 && z<18) continue;
        //evita generarea lor prea aproape de pozitia initiala a camerei.
        if (glm::length(vec2(x-9,z-19))<3.f) continue;
        trees.push_back({vec3(x,0,z), randomFloat(.8f,1.35f)});
    }
}
//matricea globala de transformare a scenei
mat4 rootMatrix() {
    mat4 m = glm::translate(mat4(1), sceneOffset);
    m = glm::rotate(m, glm::radians(sceneAngle), vec3(0,1,0));
    return glm::scale(m, vec3(sceneScale));
}
//transforma pozitia unui punct din coordonate locale in coordonate globale.
vec3 worldPoint(const mat4& m, vec3 p) { 
    return vec3(m * glm::vec4(p,1)); }
bool collision(vec3 world) {
    //Folosim inversa matricei globale a scenei pentru a transforma pozitia camerei din coordonate globale in coordonate locale.
    vec3 p = worldPoint(glm::inverse(rootMatrix()), world);
    //Coliziunea cu limitele scenei
    if (std::abs(p.x)>29 || std::abs(p.z)>29) return true;
    //Coliziunea cu cabana
    if (std::abs(p.x)<3.3f && p.z>-3.9f && p.z<1.85f) return true;
    //Coliziunea cu copacii
    for (const Tree& t : trees)
        if (glm::length(vec2(p.x-t.position.x,p.z-t.position.z))<.5f*t.size) return true; //distanta pana la copac<raza => coliziune
    return false;
}
void moveCamera(gps::MOVE_DIRECTION d,float speed){
    vec3 old=camera.getPosition();
    camera.move(d,speed);
    vec3 p=camera.getPosition();p.y=old.y;
    if(!collision(vec3(p.x,p.y,old.z)))
        old.x=p.x;
    if(!collision(vec3(old.x,p.y,p.z)))
        old.z=p.z;
    camera.setPosition(old);
}
//apelata automat atunci cand miscam mouse-ul( miscarea camerei)
void mouseCallback(GLFWwindow*,double x,double y){
    if(firstMouse){
        lastX=float(x);
        lastY=float(y);
        firstMouse=false;}
    float dx=float(x)-lastX,dy=lastY-float(y);
    lastX=float(x);
    lastY=float(y);
    if(tour)return;
    //Valoarea 0.10 reprezinta sensibilitatea rotirii camerei.
    yaw+=dx*.10f;
    pitch=glm::clamp(pitch+dy*.10f,-85.f,85.f);
    camera.rotate(pitch,yaw);
}
//actualizeaza dimensiunile framebuffer-ului si zona de randare OpenGL atunci cand redimensionam fereastra.
void resizeCallback(GLFWwindow*,int w,int h){width=w;height=h;
    glViewport(0,0,w,h);}
void keyCallback(GLFWwindow* w,int key,int,int action,int){
    if(action!=GLFW_PRESS)return;
    if(key==GLFW_KEY_ESCAPE)glfwSetWindowShouldClose(w,GL_TRUE);
    if(key>=GLFW_KEY_1&&key<=GLFW_KEY_4)mode=key-GLFW_KEY_1;
    if(key==GLFW_KEY_N)night=!night;
    if(key==GLFW_KEY_R)raining=!raining;
    if(key==GLFW_KEY_F)fog=!fog;
    if(key==GLFW_KEY_L)lamps=!lamps;
    if(key==GLFW_KEY_O)doorOpen=!doorOpen;
    if(key==GLFW_KEY_P){
        tour=!tour;
        tourTime=0;
        firstMouse=true;
    if(!tour){
        camera.setPosition({9,3.2f,19});
        yaw=-115;
        pitch=-5;
        camera.rotate(pitch,yaw);}}
    if(key==GLFW_KEY_HOME){
        sceneAngle=0;
        sceneScale=1;
        sceneOffset=vec3(0);
        camera.setPosition({9,3.2f,19});
        yaw=-115;pitch=-5;
        camera.rotate(pitch,yaw);
        tour=false;}
}
void input(float dt){
    auto down=[](int k){return glfwGetKey(window,k)==GLFW_PRESS;};
    if(tour){
        tourTime+=dt;
        float a=tourTime*.19f;
        //se deplaseaza pe o traiectorie circulara cu raza 18, in coordonatele locale ale scenei.
        vec3 p(18*std::cos(a),6.0f+1.5f*std::sin(a),18*std::sin(a));
        mat4 root=rootMatrix();
        p=worldPoint(root,p);
        camera.setPosition(p);
        vec3 d=glm::normalize(worldPoint(root,{0,2.2f,0})-p);
        yaw=glm::degrees(std::atan2(d.z,d.x));
        pitch=glm::degrees(std::asin(d.y));
        camera.rotate(pitch,yaw);
    }else{
        float speed=(down(GLFW_KEY_LEFT_SHIFT)?7.f:4.f)*dt;
        if(down(GLFW_KEY_W))
            moveCamera(gps::MOVE_FORWARD,speed);
    if(down(GLFW_KEY_S))
        moveCamera(gps::MOVE_BACKWARD,speed);
        if(down(GLFW_KEY_A))
            moveCamera(gps::MOVE_LEFT,speed);
    if(down(GLFW_KEY_D))
        moveCamera(gps::MOVE_RIGHT,speed);
    }
    if(down(GLFW_KEY_Q))sceneAngle+=35*dt;
    if(down(GLFW_KEY_E))sceneAngle-=35*dt;
    if(down(GLFW_KEY_EQUAL)||down(GLFW_KEY_KP_ADD))sceneScale+=dt*.5f;
    if(down(GLFW_KEY_MINUS)||down(GLFW_KEY_KP_SUBTRACT))sceneScale-=dt*.5f;
    sceneScale=glm::clamp(sceneScale,.5f,2.f);
    if(down(GLFW_KEY_LEFT))sceneOffset.x-=3*dt;
    if(down(GLFW_KEY_RIGHT))sceneOffset.x+=3*dt;
    if(down(GLFW_KEY_UP))sceneOffset.z-=3*dt;
    if(down(GLFW_KEY_DOWN))sceneOffset.z+=3*dt;
}

void initShadow(){
    glGenFramebuffers(1,&shadowFBO);
    glGenTextures(1,&shadowTex);
    glBindTexture(GL_TEXTURE_2D,shadowTex);
    //GL_DEPTH_COMPONENT24, deoarece nu memoram culori RGB, ci valori de adancime cu precizie de 24 de biti.nullptr inseamna ca nu incarcam o imagine existenta.
    glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,SHADOW_SIZE,SHADOW_SIZE,0,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_BORDER);
    float border[]={1,1,1,1};
    glTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,border);
    //Prin GL_DEPTH_ATTACHMENT atasam textura la componenta de adancime a framebuffer-ului.
    glBindFramebuffer(GL_FRAMEBUFFER,shadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,shadowTex,0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Shadow framebuffer invalid");
    glBindFramebuffer(GL_FRAMEBUFFER,0);
}
//functie auxiliara prin care transmitem informatii din C++ catre shader.
//p=Identificatorul programului shader, n=Numele variabilei din shader, v=Valoarea transmisa
void u(GLuint p,const char* n,mat4 m){glUniformMatrix4fv(glGetUniformLocation(p,n),1,GL_FALSE,glm::value_ptr(m));}
void u(GLuint p,const char* n,vec3 v){glUniform3fv(glGetUniformLocation(p,n),1,glm::value_ptr(v));}
void u(GLuint p,const char* n,vec2 v){glUniform2fv(glGetUniformLocation(p,n),1,glm::value_ptr(v));}
void u(GLuint p,const char* n,float v){glUniform1f(glGetUniformLocation(p,n),v);}
void u(GLuint p,const char* n,int v){glUniform1i(glGetUniformLocation(p,n),v);}
// O singura functie de desenare, folosita si pentru umbre.
void drawModel(gps::Model3D& model, gps::Shader& shader, mat4 matrix, bool depth) {
    GLuint p = shader.shaderProgram; //fiecare program shader are un identificator unic
    u(p,"model",matrix); //Transmitem matricea obiectului catre shader.
    if (!depth) {
        //m^(-1)^T
        glm::mat3 normal = glm::inverseTranspose(glm::mat3(matrix)); //Atunci cand transformam un obiect, trebuie sa transformam si normalele
        glUniformMatrix3fv(glGetUniformLocation(p,"normalMatrix"),1,GL_FALSE,glm::value_ptr(normal));
        u(p,"tint",vec3(1)); //modificarea culorii
        u(p,"tiling",vec2(1)); //repetarea texturilor
        u(p,"shininess",24.f); //reflexia speculara
    }
    model.Draw(shader);
}
void drawObjects(gps::Shader& shader, mat4 root, bool depth, float time) {
    drawModel(scene->ground,shader,root,depth);
    // Usa are originea in balama; rotim doar modelul usii.
    mat4 door = glm::translate(root, vec3(-.68f,.46f,1.73f));
    door = glm::rotate(door, glm::radians(-doorAngle), vec3(0,1,0));
    drawModel(scene->door, shader, door, depth);
    // Flacarile isi modifica inaltimea si nu genereaza umbre.
    if (!depth) {
        mat4 fire = glm::translate(root, vec3(3.5f,.2f,3.f));
        fire = glm::scale(fire, vec3(1.f,1.f+.15f*std::sin(time*13.f),1.f));
        drawModel(scene->campfire, shader, fire, false);
    }
    //animatia copacilor 
    for (const Tree& t : trees) {
        mat4 m = glm::translate(root,t.position);
        m = glm::rotate(m,.035f*std::sin(time*2+t.position.x),vec3(0,0,1));
        m = glm::scale(m,vec3(t.size));
        drawModel(scene->tree,shader,m,depth);
    }
}
struct Drop{vec3 p;
            float speed;};
std::vector<Drop> drops;
void initRain(){
    for(int i=0;i<1300;i++)
        drops.push_back({{randomFloat(-25,25),randomFloat(0,18),randomFloat(-25,25)},randomFloat(9,15)});
    glGenVertexArrays(1,&rainVAO);
    glGenBuffers(1,&rainVBO);
    glBindVertexArray(rainVAO);
    glBindBuffer(GL_ARRAY_BUFFER,rainVBO);
    glBufferData(GL_ARRAY_BUFFER,drops.size()*2*sizeof(vec3),nullptr,GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(vec3),nullptr);
    glBindVertexArray(0);
}
void drawRain(float dt,mat4 view,mat4 projection){
    if(!raining)
        return;std::vector<vec3> v;
    v.reserve(drops.size()*2);
    vec3 c=camera.getPosition();
    for(auto& d:drops){
        //Scadem coordonata Y pentru ca picatura sa cada si marim coordonata X pentru a simula vantul
        d.p.y-=d.speed*dt;
        d.p.x+=dt*1.5f;
        if(d.p.y<.05f||std::fabs(d.p.x-c.x)>28||std::fabs(d.p.z-c.z)>28)
            d.p={c.x+randomFloat(-23,23),randomFloat(12,19),c.z+randomFloat(-23,23)};
        // Nu desenam particulele sub acoperis, in coordonatele scenei.
        vec3 local=worldPoint(glm::inverse(rootMatrix()),d.p);
        if(std::abs(local.x)<3.3f && local.z>-4.f && local.z<2.f && local.y<5.2f)continue;
        v.push_back(d.p);
        v.push_back(d.p+vec3(-.045f,.35f,0));
    }
    rainShader.useShaderProgram();GLuint p=rainShader.shaderProgram;
    u(p,"view",view);
    u(p,"projection",projection);
    glBindVertexArray(rainVAO);
    glBindBuffer(GL_ARRAY_BUFFER,rainVBO);
    //actualizeaza datele din buffer-ul GPU, deoarece pozitiile picaturilor se schimba continuu.
    glBufferSubData(GL_ARRAY_BUFFER,0,v.size()*sizeof(vec3),v.data());
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    //Fiecare picatura este reprezentata prin doua vertexuri care formeaza o linie.
    glDrawArrays(GL_LINES,0,(GLsizei)v.size());
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}
void render(float time,float dt){
    mat4 root=rootMatrix(),view=camera.getViewMatrix();
    mat4 projection=glm::perspective(glm::radians(60.f),float(width)/float(height),.1f,150.f);
    //stabileste directia catre sursa de lumina.Nu avem o pozitie a soarelui, ci doar un vector de directie.
    vec3 sun=glm::normalize(night?vec3(-.45f,.63f,-.52f):vec3(-.65f,.85f,.42f));
    vec3 center=worldPoint(root,{0,0,0});
    float span=32*sceneScale;
    mat4 lightSpace=glm::ortho(-span,span,-span,span,.1f,160.f)*glm::lookAt(center+sun*70.f,center,vec3(0,1,0));//lookAt Matricea view a luminii si ortho matricea projection a luminii
    
    doorAngle = glm::clamp(doorAngle + (doorOpen ? 90.f : -90.f)*dt, 0.f, 80.f);
    //Desenam poligoanele complete pentru umbre
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glViewport(0,0,SHADOW_SIZE,SHADOW_SIZE);
    glBindFramebuffer(GL_FRAMEBUFFER,shadowFBO);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    //	Reducem problemele de auto-umbrire
    glPolygonOffset(1.5f,2.f);
    //Activam shaderul pentru adancime
    depthShader.useShaderProgram();
    //Transmitem matricea lightSpace
    u(depthShader.shaderProgram,"lightSpace",lightSpace);
    //Aceasta este prima randare, din perspectiva luminii.
    drawObjects(depthShader,root,true,time);

    glDisable(GL_POLYGON_OFFSET_FILL);
    //Dupa ce am generat harta de adancime, revenim la framebuffer-ul ferestrei.
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glViewport(0,0,width,height);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    vec3 fogColor=night?vec3(.009f,.017f,.036f):(raining?vec3(.22f,.28f,.31f):vec3(.40f,.55f,.67f));
    skyShader.useShaderProgram();
    //Identificatorul programului shader
    GLuint p=skyShader.shaderProgram;
    u(p,"inverseVP",glm::inverse(projection*view));
    u(p,"cameraPos",camera.getPosition());
    u(p,"sunDir",sun);
    u(p,"fogColor",fogColor);
    u(p,"night",int(night));
    glDepthMask(GL_FALSE);
    glBindVertexArray(emptyVAO);
    glDrawArrays(GL_TRIANGLES,0,3);
    glDepthMask(GL_TRUE);
    //Activam shaderul principal,
    sceneShader.useShaderProgram();
    p=sceneShader.shaderProgram;
    //Transmitem matricele
    u(p,"view",view);
    u(p,"projection",projection);
    u(p,"lightSpace",lightSpace);
    u(p,"cameraPos",camera.getPosition());
    u(p,"sunDir",sun);
    u(p,"sunColor",night?vec3(.10f,.17f,.32f):(raining?vec3(.50f,.53f,.58f):vec3(1,.88f,.69f)));
    //iluminarea generala a mediului
    u(p,"ambientColor",night?vec3(.065f,.09f,.15f):vec3(.33f,.37f,.40f));
    u(p,"fogColor",fogColor);
    u(p,"fogDensity",fog?(raining?.048f:(night?.029f:.014f)):.0f);
    u(p,"lampPos",worldPoint(root,{-2.15f,2.55f,5.f}));
    u(p,"firePos",worldPoint(root,{3.5f,.85f,3.f}));
    u(p,"firePower",(night?9.f:2.3f)*(1.f+.15f*std::sin(time*13.f)));
    u(p,"lampPower",lamps?(night?8.f:1.f):0.f);
    u(p,"spotPos",worldPoint(root,{2.15f,2.55f,5.f}));
    //Componenta Y este negativa deoarece felinarul lumineaza in jos.
    u(p,"spotDir",glm::normalize(vec3(root*glm::vec4(0,-1,0,0))));
    u(p,"spotPower",lamps?(night?10.f:1.8f):0.f);
    u(p,"renderMode",mode);
    u(p,"lampsOn",int(lamps));
    u(p,"night",int(night));
    //textura materialului ob si harta de adamcime generata anterior
    u(p,"diffuseTexture",0);
    u(p,"shadowMap",1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D,shadowTex);
    //tasta 2 f
    if(mode==1)
        glPolygonMode(GL_FRONT_AND_BACK,GL_LINE); //Aplicam modul ambelor fete ale poligonului,Desenam doar muchiile
    //Aceasta este randarea normala, din perspectiva camerei.
    drawObjects(sceneShader,root,false,time);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    drawRain(dt,view,projection);
}
void loadShader(gps::Shader& shader,const char* v,const char* f){shader.loadShader(resourcePath(v),resourcePath(f));GLint ok=0;
    glGetProgramiv(shader.shaderProgram,GL_LINK_STATUS,&ok);
    if(!ok)throw std::runtime_error(std::string("Shader invalid: ")+v);}
int main(){
    if(!glfwInit()){
        std::cerr<<"GLFW init failed\n";
        return 1;}
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,1);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES,4);
    //creez fereastra
    window=glfwCreateWindow(width,height,"ForestCabin | 1-4 modes | P tour | N night | R rain",nullptr,nullptr);
    if(!window){
        glfwTerminate();
        return 1;}
    //Initializarea bibliotecilor si a controalelor
    glfwMakeContextCurrent(window);
    glewExperimental=GL_TRUE;
    if(glewInit()!=GLEW_OK){
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;}
    glGetError();
    glfwSwapInterval(1);
    glfwGetFramebufferSize(window,&width,&height);
    glfwSetFramebufferSizeCallback(window,resizeCallback);
    glfwSetCursorPosCallback(window,mouseCallback);
    glfwSetKeyCallback(window,keyCallback);
    glfwSetInputMode(window,GLFW_CURSOR,GLFW_CURSOR_DISABLED);
    glEnable(GL_DEPTH_TEST); //permite afisarea corecta a obiectelor in functie de adancime
    glEnable(GL_MULTISAMPLE); //activeaza multisampling pentru reducerea aspectului zimtat al muchiilor.
    
    try{
        loadShader(sceneShader,"shaders/shaderStart.vert","shaders/shaderStart.frag");loadShader(depthShader,"shaders/depthMap.vert","shaders/depthMap.frag");
        loadShader(rainShader,"shaders/rain.vert","shaders/rain.frag");loadShader(skyShader,"shaders/sky.vert","shaders/sky.frag");
        //cream efectiv obiectul
        Scene models; 
        scene = &models; 
        initScene();
        initShadow();
        initRain();
    glGenVertexArrays(1,&emptyVAO);
        yaw=-115;camera.rotate(pitch,yaw);
        std::cout<<"WASD: camera | mouse: look | Q/E: rotation | +/-: scale | arrows: translation\n1: solid | 2: wireframe | 3: flat | 4: smooth\nN: night | R: rain | F: fog | L: lamps | O: door | P: tour | HOME: reset | ESC: exit\n";
        double last=glfwGetTime();
        //Aceasta bucla se executa continuu pana cand inchidem aplicatia.
        while(!glfwWindowShouldClose(window)){
            double now=glfwGetTime();
            float dt=glm::clamp(float(now-last),0.f,.05f);
            last=now;
            glfwPollEvents(); //Preluam evenimentele tastaturii si mouse-ului
            input(dt); //Actualizam camera si transformarile scenei
            if(width>0&&height>0){
                render(float(now),dt); //Calculam umbrele, luminile, animatiile si desenam scena
                glfwSwapBuffers(window); //Afisam cadrul nou pe monitor
            }
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';
    glfwDestroyWindow(window);
    glfwTerminate();return 1;}
    glDeleteTextures(1,&shadowTex);
    glDeleteFramebuffers(1,&shadowFBO);
    glDeleteBuffers(1,&rainVBO);
    glDeleteVertexArrays(1,&rainVAO);
    glDeleteVertexArrays(1,&emptyVAO);
    for(GLuint p:{sceneShader.shaderProgram,depthShader.shaderProgram,rainShader.shaderProgram,skyShader.shaderProgram})glDeleteProgram(p);
    glfwDestroyWindow(window);
    glfwTerminate();return 0;
}
