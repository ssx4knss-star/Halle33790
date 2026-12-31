#include "raylib.h"
#include "raymath.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace {
constexpr float CITY_LIMIT = 154.0f;
constexpr float ROAD_SPACING = 40.0f;
constexpr float ROAD_WIDTH = 11.0f;

struct ScooterSpec {
    const char* name;
    float maxKmh;
    float acceleration;
    Color color;
};

const std::array<ScooterSpec, 4> SCOOTERS = {{
    {"KuKirin G4", 70.0f, 24.0f, {238, 113, 35, 255}},
    {"Roveron S7", 55.0f, 20.0f, {50, 54, 63, 255}},
    {"Ninebot G2", 35.0f, 15.0f, {150, 157, 168, 255}},
    {"Ninebot G2 Vesk", 90.0f, 31.0f, {45, 205, 235, 255}}
};

enum class Screen { Menu, Playing, Paused, Busted };
struct Building { float x, z, w, d, h; Color color; bool church; };
struct PoliceCar { Vector3 pos; float yaw; bool active; };
struct Pyro { bool active; Vector3 pos, vel; float fuse; int type; };
struct Particle { Vector3 pos, vel; float life, maxLife; Color color; float size; };

struct Game {
    Screen screen = Screen::Menu;
    int scooter = 3;
    int pyroType = 0;
    Vector3 pos = {0, 0, 55};
    float yaw = 0, speed = 0, height = 0, verticalSpeed = 0;
    float wanted = 0, sinceThrow = 100, throwCooldown = 0, flash = 0, shake = 0;
    bool firstPerson = false, largeMap = false;
    std::vector<Building> buildings;
    std::array<PoliceCar, 4> police;
    std::array<Pyro, 12> pyros{};
    std::vector<Particle> particles;
};

Vector3 Forward(float yaw) { return {std::sin(yaw), 0, -std::cos(yaw)}; }
Vector3 Right(float yaw) { return {std::cos(yaw), 0, std::sin(yaw)}; }
Vector3 Local(Vector3 origin, float yaw, float x, float y, float z) {
    Vector3 f = Forward(yaw), r = Right(yaw);
    return {origin.x + r.x*x + f.x*(-z), origin.y+y, origin.z+r.z*x+f.z*(-z)};
}
float DistanceXZ(Vector3 a, Vector3 b) { return std::hypot(a.x-b.x, a.z-b.z); }

void BuildCity(Game& g) {
    g.buildings.clear();
    const Color palette[] = {{191,174,153,255},{157,166,174,255},{202,190,169,255},{139,151,159,255},{177,139,119,255}};
    for (int i=-4; i<4; ++i) for (int j=-4; j<4; ++j) {
        Building b;
        b.x = i*ROAD_SPACING+20; b.z = j*ROAD_SPACING+20;
        b.w = 19+(std::abs(i*7+j*3)%5); b.d = 19+(std::abs(i*2+j*5)%5);
        b.h = 8+(std::abs(i*11+j*13)%16);
        b.color = palette[std::abs(i*3+j*7)%5]; b.church = (i==0 && j==0);
        if (b.church) { b.w=18; b.d=25; b.h=14; b.color={202,194,176,255}; }
        g.buildings.push_back(b);
    }
}

void ResetRun(Game& g) {
    g.pos={0,0,55}; g.yaw=0; g.speed=0; g.height=0; g.verticalSpeed=0;
    g.wanted=0; g.sinceThrow=100; g.throwCooldown=0; g.flash=0; g.shake=0;
    for (auto& p:g.pyros) p.active=false;
    g.particles.clear();
    const Vector3 starts[]={{-35,0,15},{40,0,-45},{-70,0,-80},{70,0,80}};
    for (size_t i=0;i<g.police.size();++i) g.police[i]={starts[i],0,false};
}

bool HitsBuilding(const Game& g, Vector3 p) {
    if (std::abs(p.x)>CITY_LIMIT || std::abs(p.z)>CITY_LIMIT) return true;
    for (const auto& b:g.buildings)
        if (std::abs(p.x-b.x)<b.w/2+0.55f && std::abs(p.z-b.z)<b.d/2+0.55f) return true;
    return false;
}

void AddParticle(Game& g, Vector3 p, Vector3 v, float life, Color c, float size) {
    if (g.particles.size()>450) g.particles.erase(g.particles.begin());
    g.particles.push_back({p,v,life,life,c,size});
}

void Explode(Game& g, Pyro& p) {
    p.active=false;
    const float radius=p.type==0?3.0f:4.5f;
    g.flash=p.type==0?0.18f:0.30f; g.shake=p.type==0?0.35f:0.65f;
    g.wanted=std::min(5.0f,g.wanted+(p.type==0?1.15f:1.75f)); g.sinceThrow=0;
    for (int i=0;i<34;++i) {
        float a=i*2.399f, up=0.8f+(i%7)*0.35f, force=1.5f+(i%5)*0.55f;
        Color c=i%3==0?Color{255,195,65,255}:(i%3==1?Color{255,91,48,255}:Color{220,225,230,150});
        AddParticle(g,p.pos,{std::cos(a)*force,up,std::sin(a)*force},0.65f+(i%6)*0.13f,c,p.type==0?0.10f:0.15f);
    }
    for (int i=0;i<12;++i) {
        float a=i*0.524f;
        AddParticle(g,p.pos,{std::cos(a)*radius*0.35f,0.6f+(i%3)*0.25f,std::sin(a)*radius*0.35f},1.8f,{155,161,169,115},0.35f);
    }
}

void ThrowPyro(Game& g) {
    if (g.throwCooldown>0) return;
    for (auto& p:g.pyros) if (!p.active) {
        Vector3 f=Forward(g.yaw);
        p.active=true; p.type=g.pyroType; p.fuse=g.pyroType==0?1.15f:1.45f;
        p.pos=Vector3Add(g.pos,{f.x,1.25f+g.height,f.z});
        p.vel={f.x*9,5.2f,f.z*9}; g.throwCooldown=0.55f;
        return;
    }
}

void Update(Game& g, float dt) {
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (g.screen==Screen::Playing) g.screen=Screen::Paused;
        else if (g.screen==Screen::Paused) g.screen=Screen::Playing;
    }
    if (g.screen==Screen::Menu) {
        if (IsKeyPressed(KEY_LEFT)) g.scooter=(g.scooter+3)%4;
        if (IsKeyPressed(KEY_RIGHT)) g.scooter=(g.scooter+1)%4;
        for (int i=0;i<4;++i) if (IsKeyPressed(KEY_ONE+i)) g.scooter=i;
        if (IsKeyPressed(KEY_ENTER)) { ResetRun(g); g.screen=Screen::Playing; }
        return;
    }
    if (g.screen==Screen::Busted) {
        if (IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_R)) { ResetRun(g); g.screen=Screen::Playing; }
        if (IsKeyPressed(KEY_ESCAPE)) g.screen=Screen::Menu;
        return;
    }
    if (g.screen!=Screen::Playing) return;

    if (IsKeyPressed(KEY_R)) { ResetRun(g); return; }
    if (IsKeyPressed(KEY_V)) g.firstPerson=!g.firstPerson;
    if (IsKeyPressed(KEY_M)) g.largeMap=!g.largeMap;
    if (IsKeyPressed(KEY_ONE)) g.pyroType=0;
    if (IsKeyPressed(KEY_TWO)) g.pyroType=1;
    if (IsKeyPressed(KEY_F)||IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ThrowPyro(g);

    const auto& spec=SCOOTERS[g.scooter];
    float throttle=IsKeyDown(KEY_W)||IsKeyDown(KEY_UP)?1.0f:0.0f;
    float brake=IsKeyDown(KEY_S)||IsKeyDown(KEY_DOWN)?1.0f:0.0f;
    float steer=(IsKeyDown(KEY_D)||IsKeyDown(KEY_RIGHT)?1.0f:0.0f)-(IsKeyDown(KEY_A)||IsKeyDown(KEY_LEFT)?1.0f:0.0f);
    float boost=IsKeyDown(KEY_LEFT_SHIFT)?1.12f:1.0f;
    if (throttle) g.speed+=spec.acceleration*boost*dt;
    else g.speed-=7.5f*dt;
    if (brake) g.speed-=42.0f*dt;
    g.speed=std::clamp(g.speed,0.0f,spec.maxKmh*boost);
    float steerRate=(1.75f-std::min(g.speed/150.0f,0.65f))*std::min(1.0f,g.speed/8.0f+0.12f);
    g.yaw+=steer*steerRate*dt;
    Vector3 old=g.pos, f=Forward(g.yaw);
    g.pos=Vector3Add(g.pos,Vector3Scale(f,g.speed/3.6f*dt));
    if (HitsBuilding(g,g.pos)) { g.pos=old; g.speed*=0.12f; g.shake=0.25f; }

    if (IsKeyPressed(KEY_SPACE)&&g.height<=0.001f) g.verticalSpeed=4.5f;
    g.verticalSpeed-=12.0f*dt; g.height+=g.verticalSpeed*dt;
    if (g.height<0) { g.height=0; g.verticalSpeed=0; }

    g.throwCooldown=std::max(0.0f,g.throwCooldown-dt);
    g.sinceThrow+=dt; g.flash=std::max(0.0f,g.flash-dt); g.shake=std::max(0.0f,g.shake-dt*1.7f);
    for (auto& p:g.pyros) if (p.active) {
        p.fuse-=dt; p.vel.y-=9.8f*dt; p.pos=Vector3Add(p.pos,Vector3Scale(p.vel,dt));
        if (p.pos.y<0.12f) { p.pos.y=0.12f; p.vel.y=std::abs(p.vel.y)*0.28f; p.vel.x*=0.75f; p.vel.z*=0.75f; }
        if (p.fuse<=0) Explode(g,p);
    }
    for (auto& p:g.particles) { p.life-=dt; p.vel.y-=1.8f*dt; p.pos=Vector3Add(p.pos,Vector3Scale(p.vel,dt)); }
    g.particles.erase(std::remove_if(g.particles.begin(),g.particles.end(),[](const Particle& p){return p.life<=0;}),g.particles.end());

    float nearest=1000;
    for (size_t i=0;i<g.police.size();++i) {
        auto& cop=g.police[i]; cop.active=g.wanted>i*1.05f;
        if (!cop.active) continue;
        Vector3 to={g.pos.x-cop.pos.x,0,g.pos.z-cop.pos.z};
        float dist=Vector3Length(to); nearest=std::min(nearest,dist);
        Vector3 dir=dist>0.1f?Vector3Scale(to,1.0f/dist):Vector3{0,0,1};
        cop.yaw=std::atan2(dir.x,-dir.z);
        float copSpeed=12.5f+g.wanted*1.55f;
        Vector3 next=Vector3Add(cop.pos,Vector3Scale(dir,copSpeed*dt));
        if (!HitsBuilding(g,next)) cop.pos=next;
        else {
            Vector3 side={dir.z,0,-dir.x};
            Vector3 detour=Vector3Add(cop.pos,Vector3Scale(side,copSpeed*dt));
            if (!HitsBuilding(g,detour)) cop.pos=detour;
        }
        if (DistanceXZ(cop.pos,g.pos)<2.2f && g.height<1.0f) { g.screen=Screen::Busted; g.speed=0; }
    }
    if (g.sinceThrow>14 && nearest>48) g.wanted=std::max(0.0f,g.wanted-dt*0.18f);
}

void DrawWheel(Vector3 center, float yaw) {
    Vector3 r=Right(yaw), a=Vector3Add(center,Vector3Scale(r,-0.13f)), b=Vector3Add(center,Vector3Scale(r,0.13f));
    DrawCylinderEx(a,b,0.23f,0.23f,14,{20,23,28,255});
    DrawCylinderEx(Vector3Add(a,Vector3Scale(r,-0.01f)),Vector3Add(b,Vector3Scale(r,0.01f)),0.10f,0.10f,12,{160,170,180,255});
}

void DrawScooter(const Game& g) {
    Vector3 p=g.pos; p.y+=g.height; Color c=SCOOTERS[g.scooter].color;
    DrawCube({p.x,0.025f,p.z},0.85f,0.025f,1.75f,{0,0,0,80});
    DrawWheel(Local(p,g.yaw,0,0.25f,-0.57f),g.yaw);
    DrawWheel(Local(p,g.yaw,0,0.25f,0.57f),g.yaw);
    DrawCubeEx(Local(p,g.yaw,0,0.36f,0),{0.48f,0.13f,1.28f},{0,1,0},g.yaw*RAD2DEG,c);
    DrawCylinderEx(Local(p,g.yaw,0,0.38f,-0.5f),Local(p,g.yaw,0,1.30f,-0.42f),0.045f,0.045f,10,{40,45,52,255});
    DrawCylinderEx(Local(p,g.yaw,-0.39f,1.30f,-0.42f),Local(p,g.yaw,0.39f,1.30f,-0.42f),0.035f,0.035f,10,{25,28,32,255});
    DrawSphere(Local(p,g.yaw,0,1.17f,-0.45f),0.075f,{225,245,255,255});
    if (!g.firstPerson) {
        DrawCylinderEx(Local(p,g.yaw,-0.17f,0.45f,0.2f),Local(p,g.yaw,-0.15f,0.97f,0.05f),0.09f,0.11f,8,{38,45,66,255});
        DrawCylinderEx(Local(p,g.yaw,0.17f,0.45f,0.2f),Local(p,g.yaw,0.15f,0.97f,0.05f),0.09f,0.11f,8,{38,45,66,255});
        DrawCubeEx(Local(p,g.yaw,0,1.17f,0.02f),{0.50f,0.65f,0.30f},{0,1,0},g.yaw*RAD2DEG,{235,100,45,255});
        DrawSphere(Local(p,g.yaw,0,1.65f,-0.03f),0.20f,{225,180,145,255});
        DrawSphere(Local(p,g.yaw,0,1.76f,-0.03f),0.215f,{35,42,52,255});
        DrawCylinderEx(Local(p,g.yaw,-0.25f,1.36f,0),Local(p,g.yaw,-0.30f,1.30f,-0.40f),0.065f,0.065f,8,{225,180,145,255});
        DrawCylinderEx(Local(p,g.yaw,0.25f,1.36f,0),Local(p,g.yaw,0.30f,1.30f,-0.40f),0.065f,0.065f,8,{225,180,145,255});
    }
}

void DrawPoliceCar(const PoliceCar& cop, float time) {
    Vector3 p=cop.pos;
    DrawCubeEx({p.x,0.55f,p.z},{1.85f,0.65f,4.0f},{0,1,0},cop.yaw*RAD2DEG,{225,232,237,255});
    DrawCubeEx({p.x,1.02f,p.z},{1.58f,0.55f,1.95f},{0,1,0},cop.yaw*RAD2DEG,{45,72,93,255});
    for (float x: {-0.86f,0.86f}) for (float z:{-1.25f,1.25f}) DrawWheel(Local(p,cop.yaw,x,0.34f,z),cop.yaw);
    Color flash=std::fmod(time,0.5f)<0.25f?Color{50,125,255,255}:Color{120,210,255,255};
    DrawCubeEx(Local(p,cop.yaw,-0.38f,1.39f,0),{0.65f,0.14f,0.22f},{0,1,0},cop.yaw*RAD2DEG,flash);
    DrawCubeEx(Local(p,cop.yaw,0.38f,1.39f,0),{0.65f,0.14f,0.22f},{0,1,0},cop.yaw*RAD2DEG,flash);
}

void DrawCity(const Game& g) {
    DrawPlane({0,0,0},{340,340},{80,99,84,255});
    for (int i=-4;i<=4;++i) {
        float q=i*ROAD_SPACING;
        DrawCube({q,0.015f,0},ROAD_WIDTH,0.03f,320,{49,54,61,255});
        DrawCube({0,0.016f,q},320,0.03f,ROAD_WIDTH,{49,54,61,255});
        for (int d=-150;d<150;d+=8) {
            DrawCube({q,0.04f,(float)d},0.14f,0.02f,3.4f,{225,215,170,180});
            DrawCube({(float)d,0.04f,q},3.4f,0.02f,0.14f,{225,215,170,180});
        }
    }
    for (const auto& b:g.buildings) {
        DrawCube({b.x,b.h/2,b.z},b.w,b.h,b.d,b.color);
        DrawCubeWires({b.x,b.h/2,b.z},b.w,b.h,b.d,{70,75,80,170});
        DrawCube({b.x,b.h+0.18f,b.z},b.w+0.35f,0.36f,b.d+0.35f,{73,77,83,255});
        for (float y=2.3f;y<b.h-1;y+=2.8f) for (float x=-b.w/2+2;x<b.w/2-1;x+=3.2f)
            DrawCube({b.x+x,y,b.z-b.d/2-0.025f},1.25f,1.35f,0.05f,((int)(x+y))%3?Color{95,145,165,255}:Color{244,201,112,255});
        if (b.church) {
            DrawCube({b.x,b.h+6,b.z},5.0f,12.0f,5.0f,{187,180,163,255});
            DrawCylinder({b.x,b.h+16,b.z},0,3.8f,8.0f,4,{64,77,79,255});
        }
    }
    for (int i=-3;i<=3;++i) for (int j=-3;j<=3;++j) {
        float x=i*ROAD_SPACING+7.0f,z=j*ROAD_SPACING+7.0f;
        DrawCylinder({x,1.8f,z},0.07f,0.10f,3.6f,8,{50,55,58,255});
        DrawSphere({x,3.65f,z},0.20f,{255,220,145,255});
        DrawCylinder({x+7,0.8f,z+7},0.16f,0.22f,1.6f,8,{92,66,48,255});
        DrawCylinder({x+7,2.8f,z+7},0,1.35f,3.0f,7,{43,83,69,255});
    }
}

void DrawMap(const Game& g, bool large) {
    int size=large?360:150, x=GetScreenWidth()-size-22, y=large?100:22;
    DrawRectangle(x-8,y-8,size+16,size+16,{12,18,25,205});
    DrawRectangleLines(x-8,y-8,size+16,size+16,{145,190,205,180});
    auto map=[&](float wx,float wz){return Vector2{x+size/2+wx*(size/(CITY_LIMIT*2)),y+size/2+wz*(size/(CITY_LIMIT*2))};};
    for (int i=-4;i<=4;++i) {
        auto a=map(i*ROAD_SPACING,-CITY_LIMIT),b=map(i*ROAD_SPACING,CITY_LIMIT);
        DrawLine((int)a.x,(int)a.y,(int)b.x,(int)b.y,{70,82,90,180});
        a=map(-CITY_LIMIT,i*ROAD_SPACING);b=map(CITY_LIMIT,i*ROAD_SPACING);
        DrawLine((int)a.x,(int)a.y,(int)b.x,(int)b.y,{70,82,90,180});
    }
    for (const auto& cop:g.police) if (cop.active) { auto p=map(cop.pos.x,cop.pos.z); DrawCircleV(p,large?5:3,{65,145,255,255}); }
    auto p=map(g.pos.x,g.pos.z); DrawCircleV(p,large?7:5,{70,240,225,255});
    DrawText("HALLE 33790",x,y+size+8,14,{215,230,235,255});
}

void DrawHud(const Game& g) {
    DrawRectangle(18,18,270,116,{12,18,25,205});
    DrawText(TextFormat("%03d",(int)std::round(g.speed)),32,24,52,{235,247,250,255});
    DrawText("KM/H",147,55,18,{125,220,230,255});
    DrawText(SCOOTERS[g.scooter].name,32,86,19,{235,247,250,255});
    DrawText(g.pyroType==0?"[1] Dumbum 5G":"[2] Cobra 6",32,111,16,g.pyroType==0?Color{255,193,75,255}:Color{255,112,67,255});
    DrawText("WANTED",22,151,16,{220,230,235,255});
    for (int i=0;i<5;++i) DrawText("*",22+i*27,171,32,g.wanted>i?Color{255,85,78,255}:Color{70,78,87,255});
    DrawText("W/S ride  A/D steer  SPACE jump",22,GetScreenHeight()-66,16,{235,240,242,255});
    DrawText("F / LMB throw  1/2 select  V camera  M map  ESC pause",22,GetScreenHeight()-40,16,{235,240,242,255});
    DrawMap(g,g.largeMap);
    if (g.wanted>0) DrawText("POLIZEI SUCHT DICH",GetScreenWidth()/2-145,25,25,{255,100,90,255});
}

void DrawCentered(const char* text,int y,int size,Color color) {
    DrawText(text,(GetScreenWidth()-MeasureText(text,size))/2,y,size,color);
}

void DrawOverlay(const Game& g) {
    if (g.screen==Screen::Playing) return;
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{8,12,21,185});
    if (g.screen==Screen::Menu) {
        DrawCentered("HALLE 33790",105,62,{235,245,246,255});
        DrawCentered("SCOOTER ESCAPE",177,27,{74,222,231,255});
        DrawCentered("GARAGE - LEFT / RIGHT OR 1-4",250,20,{200,211,218,255});
        DrawCentered(SCOOTERS[g.scooter].name,293,38,SCOOTERS[g.scooter].color);
        DrawCentered(TextFormat("ARCADE TOP SPEED: %d KM/H",(int)SCOOTERS[g.scooter].maxKmh),345,23,{240,240,232,255});
        DrawCentered("Ride through a stylized Halle, throw virtual fireworks and escape the police.",400,18,{205,214,219,255});
        DrawCentered("ENTER - START",470,28,{150,240,170,255});
        DrawCentered("This is a fictional arcade city, not an exact street map.",535,16,{150,163,173,255});
    } else if (g.screen==Screen::Paused) {
        DrawCentered("PAUSE",245,58,{235,245,246,255});
        DrawCentered("ESC - CONTINUE   |   R - RESTART",330,22,{170,230,235,255});
    } else {
        DrawCentered("BUSTED",225,65,{255,100,85,255});
        DrawCentered("The police stopped your scooter.",315,23,{230,235,237,255});
        DrawCentered("ENTER / R - TRY AGAIN",380,25,{150,240,170,255});
        DrawCentered("ESC - GARAGE",425,19,{190,205,213,255});
    }
}
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
    InitWindow(1280,720,"Halle 33790 - Scooter Escape [C++ / raylib]");
    SetTargetFPS(60);
    Game game; BuildCity(game); ResetRun(game);
    Camera3D camera{}; camera.up={0,1,0}; camera.fovy=65; camera.projection=CAMERA_PERSPECTIVE;
    while (!WindowShouldClose()) {
        float dt=std::min(GetFrameTime(),0.05f); Update(game,dt);
        Vector3 f=Forward(game.yaw);
        float shake=game.shake>0?std::sin(GetTime()*65)*game.shake*0.18f:0;
        if (game.firstPerson) {
            camera.position={game.pos.x+f.x*0.15f,game.pos.y+1.48f+game.height+shake,game.pos.z+f.z*0.15f};
            camera.target={camera.position.x+f.x*15,camera.position.y-0.25f,camera.position.z+f.z*15};
        } else {
            camera.position={game.pos.x-f.x*5.6f+shake,game.pos.y+3.1f+game.height,game.pos.z-f.z*5.6f};
            camera.target={game.pos.x+f.x*2.4f,game.pos.y+0.9f+game.height,game.pos.z+f.z*2.4f};
        }
        BeginDrawing();
        ClearBackground({142,176,197,255});
        BeginMode3D(camera);
        DrawCity(game); DrawScooter(game);
        for (const auto& cop:game.police) if (cop.active) DrawPoliceCar(cop,(float)GetTime());
        for (const auto& p:game.pyros) if (p.active) DrawSphere(p.pos,p.type==0?0.09f:0.13f,p.type==0?Color{255,190,60,255}:Color{255,80,50,255});
        for (const auto& p:game.particles) { Color c=p.color; c.a=(unsigned char)(c.a*std::clamp(p.life/p.maxLife,0.0f,1.0f)); DrawSphere(p.pos,p.size,c); }
        EndMode3D();
        if (game.flash>0) DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{255,225,175,(unsigned char)(game.flash*380)});
        if (game.screen==Screen::Playing||game.screen==Screen::Paused) DrawHud(game);
        DrawOverlay(game);
        EndDrawing();
    }
    CloseWindow(); return 0;
}
