#include "vr_motion.hpp"
#include <iostream>
#include <stdexcept>

using namespace vesper::vr;
namespace {
void expect(bool ok,const char* message) {if(!ok) throw std::runtime_error(message);}
bool near(float a,float b,float eps=.003f) {return std::abs(a-b)<eps;}

void roomScale() {
    Locomotion body;
    MotionRoom room;
    Pose eye{{0,1.58f,0},{}};
    const std::array<std::optional<Pose>,2> empty{};
    auto tick=[&]{body.step(1.f/90,eye,empty,{},room);};
    tick();
    expect(near(body.standingEyeHeight,1.58f),"calibration");
    eye.p.x=.15f;eye.q=iron::angles(.72f);tick();
    expect(near(body.head.p.x,.15f) && near(body.yaw,.72f),"room-scale walk and turn");
    eye.p.y=1.12f;tick(); expect(body.posture==Posture::Crouching,"crouch");
    eye.p.y=.75f;tick();eye.p.y=.36f;tick();expect(body.posture==Posture::Prone,"prone");
    eye.p.y=.85f;tick();eye.p.y=1.30f;tick();eye.p.y=1.58f;tick();
    expect(!body.airborne && body.posture==Posture::Standing,"standing up falsely counted as jump");
    for (int i=0;i<10;++i) {eye.p.y+=.012f;tick();}
    expect(body.airborne && near(body.head.p.y,eye.p.y),"physical jump double-counted or lost");
    eye.p.y=1.58f;tick();expect(!body.airborne,"land");
    for(int i=0;i<24;++i){eye.p.x+=.1f;tick();}
    expect(near(body.head.p.x,room.maxX-room.bodyRadius),"wall");
    eye.p.x-=.1f;tick();expect(body.head.p.x<room.maxX-room.bodyRadius-.09f,"leave wall");
    eye.p.y+=.5f;body.step(.3f,eye,empty,{},room);expect(!body.airborne,"jump on lost frame");
}

void climb() {
    Locomotion body;
    MotionRoom room;
    Pose eye{{0,1.66f,-1.f},{}};
    const Vec3 rung=room.holds[2];
    std::array<std::optional<Pose>,2> hands{Pose{rung+Vec3{.4f,0,0},{}},std::nullopt};
    std::array<bool,2> down{};
    auto tick=[&]{body.step(.01f,eye,hands,down,room);};
    tick(); down[0]=true; tick(); hands[0]->p=rung; tick();
    expect(!body.climbing,"held trigger snagged passing rung");
    down[0]=false;tick();down[0]=true;tick();expect(body.attached()[0],"left grab");
    for(int i=0;i<15;++i){hands[0]->p.y-=.025f;tick();}
    expect(near(body.offset.y,.375f),"climb pull");
    hands[1]=Pose{room.holds[5]-body.offset,{}};down[1]=true;tick();
    expect(body.attached()[1],"transfer to second grip");
    down[0]=false;tick();
    for(int i=0;i<36;++i){hands[1]->p.y-=.025f;tick();}
    expect(body.offset.y>room.platforms[0].top,"reached ledge");
    for(int i=0;i<8;++i){eye.p.z-=.1f;tick();}
    down[1]=false;tick();expect(body.airborne && !body.climbing,"fall after release");
    for(int i=0;i<100;++i) tick();
    expect(!body.airborne && near(body.offset.y,room.platforms[0].top),"land on ledge");
    for(int i=0;i<14;++i){eye.p.z+=.1f;tick();}
    for(int i=0;i<100;++i) tick();
    expect(!body.airborne && near(body.offset.y,room.floorY),"land on dungeon floor");
    expect(near(room.floorAt({0,2.f,-1.85f}),room.platforms[0].top),"item drop on ledge");
}

void swing(float hz) {
    const float dt=1.f/hz;
    WeightedWeapon light,heavy;
    Vec3 tip{0,0,-.65f};
    Pose grip{{0,1.2f,-.3f},{}};
    light.step(dt,grip,tip,.6f);heavy.step(dt,grip,tip,4.f);
    int starts=0;float earlyHeavy=0,earlyLight=0;
    for (int i=0;i<int(hz*.65f);++i) {
        const float t=(i+1)*dt;
        grip.q=iron::angles(std::min(t*5.f,1.f));
        const auto l=light.step(dt,grip,tip,.6f),h=heavy.step(dt,grip,tip,4.f);
        if (t<=.09f) {
            const Vec3 measured=vesper::hands::apply(grip,tip);
            earlyHeavy=length(h.to-measured);earlyLight=length(l.to-measured);
        }
        if(l.started) ++starts;
    }
    expect(earlyHeavy>earlyLight+.018f && starts==1,"angular weight or deliberate stroke edge");
    expect(!light.step(dt,grip,tip,.6f).active,"stroke failed to settle");
    for (int i=0;i<int(hz*.25f);++i) {
        grip.p.x+=dt*1.25f;
        if(light.step(dt,grip,tip,.6f).started) ++starts;
    }
    expect(starts==2,"translation did not rearm");
    grip.p.x+=2;
    expect(!light.step(dt,grip,tip,.6f).active,"recenter fabricated stroke");
    const Support support=std::pair{Vec3{0,0,-.3f},grip.p+Vec3{.3f,0,0}};
    const auto s=light.step(dt,grip,tip,.6f,support);
    expect(!s.started && length(vesper::hands::apply(s.pose,{0,0,-.3f})-support->second)<.005f,"two hand contact");
    MotionRoom room;
    WeightedWeapon blocked;
    Pose nearWall{{1.65f,1,0},{}};
    Vec3 edge{.6f,0,-.1f};
    for(int i=0;i<int(hz);++i) {
        auto impact=blocked.step(dt,nearWall,edge,.8f,{},{},&room);
        expect(impact.to.x<=room.maxX+.001f && near(impact.pose.p.x,nearWall.p.x),"wall deflection");
        expect(!impact.started,"resting against wall registered as a stroke");
    }
    light.reset();
    expect(!light.step(dt,grip,tip,.6f).active,"tracking regain stroke");
    const Vec3 walk{0,0,-1.5f*dt};
    for (int i=0;i<int(hz);++i) {
        grip.p=grip.p+walk;
        expect(!light.step(dt,grip,tip,.6f,{},walk).active,"walking triggered a stroke");
    }
}
void flexibleWeapon(float hz) {
    const float dt=1.f/hz;
    Pose grip{{0,1.3f,0},{}};
    const Vec3 end{0,0,-1.12f},stock{0,0,-.30f};
    WeightedWeapon pole;
    auto step=[&](const Support& s={}){
        return pole.step(dt,grip,end,3.8f,s,{},nullptr,true);
    };
    auto unbraced=step();
    expect(unbraced.to.y<grip.p.y-.30f,"unbraced long weapon did not sag");
    Support held=std::pair{stock,vesper::hands::apply(grip,stock)};
    auto braced=step(held);
    expect(braced.to.y>unbraced.to.y+.22f,"foregrip failed to steady long weapon");
    expect(length(pole.point(stock)-held->second)<.001f,"flex detached the supporting grip");

    auto settled=step();
    const auto rigid=[&](Vec3 p){return vesper::hands::apply(settled.pose,p);};
    float peak=0,returnTravel=0;
    for(int i=0;i<int(hz*.72f);++i) {
        const float t=(i+1)*dt;
        grip.p.x=.3f*std::min(t/.12f,1.f);
        settled=step();
        const auto bend=pole.point(end)-rigid(end);
        peak=std::max(peak,-bend.x);
        if(t>.16f)returnTravel=std::max(returnTravel,bend.x);
        expect(length(pole.point({})-settled.pose.p)<.0001f,"spring displaced the handle joint");
        expect(length(settled.to-pole.point(end))<.0001f,"mesh endpoint and contact disagree");
        const auto middle=length(pole.point(end*.5f)-rigid(end*.5f));
        expect(middle<=length(bend)*.43f+.001f,"shaft deformation is rigid tilt");
        const auto tangent=unit(pole.point(end)-pole.point(end*.999f));
        expect(dot(tangent,pole.direction(end,{0,0,-1}))>.999f,"muzzle left the curved barrel");
    }
    expect(peak>.025f && returnTravel>.008f,"blade did not lag and rebound on reversal");
    pole.reset();auto fresh=step();
    expect(!fresh.active && near(fresh.to.x,grip.p.x),"old transverse motion survived tracking loss");
}

}

int main() try {
    roomScale();climb();for(float hz:{60.f,72.f,90.f,120.f}){swing(hz);flexibleWeapon(hz);}
    std::cout<<"Room-scale pose, jump, climb, ledge collision, mass and two-hand swing checks passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
