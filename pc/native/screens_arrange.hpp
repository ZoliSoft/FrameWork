#pragma once
#include "../../native/monitor_controls.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdint>
#include <vector>

namespace screens {
struct Point { float x = 0, y = 0, z = 0; };
struct Matrix { float m[3][4]{{1,0,0,0}, {0,1,0,0}, {0,0,1,0}}; };
struct Layout { float x = 0, y = 1.4f, z = -1.5f, yaw = 0, width = 2, curvature=0, pitch=0, roll=0; };
inline Point apply(const Matrix &m, Point p) {
  return {m.m[0][0]*p.x + m.m[0][1]*p.y + m.m[0][2]*p.z + m.m[0][3],
          m.m[1][0]*p.x + m.m[1][1]*p.y + m.m[1][2]*p.z + m.m[1][3],
          m.m[2][0]*p.x + m.m[2][1]*p.y + m.m[2][2]*p.z + m.m[2][3]};
}
inline Point rotate(const Matrix &m,Point p) {
  return {m.m[0][0]*p.x+m.m[0][1]*p.y+m.m[0][2]*p.z,
          m.m[1][0]*p.x+m.m[1][1]*p.y+m.m[1][2]*p.z,
          m.m[2][0]*p.x+m.m[2][1]*p.y+m.m[2][2]*p.z};
}
inline Point inverseRotate(const Matrix &m,Point p) {
  return {m.m[0][0]*p.x+m.m[1][0]*p.y+m.m[2][0]*p.z,
          m.m[0][1]*p.x+m.m[1][1]*p.y+m.m[2][1]*p.z,
          m.m[0][2]*p.x+m.m[1][2]*p.y+m.m[2][2]*p.z};
}
inline Matrix frame(const Layout &l) {
  constexpr float rad=3.14159265358979323846f/180;
  const float cy=std::cos(l.yaw*rad),sy=std::sin(l.yaw*rad),cp=std::cos(l.pitch*rad),sp=std::sin(l.pitch*rad),
      cr=std::cos(l.roll*rad),sr=std::sin(l.roll*rad);
  return {{{cy*cr+sy*sp*sr,-cy*sr+sy*sp*cr,sy*cp,l.x},
           {cp*sr,cp*cr,-sp,l.y},
           {-sy*cr+cy*sp*sr,sy*sr+cy*sp*cr,cy*cp,l.z}}};
}
inline void angles(const Matrix &m,Layout &l) {
  constexpr float deg=180/3.14159265358979323846f;
  l.pitch=std::asin(std::clamp(-m.m[1][2],-1.0f,1.0f))*deg;
  if(std::abs(std::cos(l.pitch/deg))>0.0001f){
    l.yaw=std::atan2(m.m[0][2],m.m[2][2])*deg;l.roll=std::atan2(m.m[1][0],m.m[1][1])*deg;
  }else{l.yaw=std::atan2(-m.m[2][0],m.m[0][0])*deg;l.roll=0;}
}
inline Matrix rotationDelta(const Matrix &now,const Matrix &before) {
  Matrix out;
  for(int r=0;r<3;++r)for(int c=0;c<3;++c){out.m[r][c]=0;for(int k=0;k<3;++k)out.m[r][c]+=now.m[r][k]*before.m[c][k];}
  return out;
}
inline Matrix composeRotation(const Matrix &a,const Matrix &b) {
  Matrix out;
  for(int r=0;r<3;++r)for(int c=0;c<3;++c){out.m[r][c]=0;for(int k=0;k<3;++k)out.m[r][c]+=a.m[r][k]*b.m[k][c];}
  return out;
}
// Texture coordinates from the actual flat/cylindrical hit, at any orientation.
inline bool surfaceUV(Point hit,const Layout &layout,float aspect,float &u,float &v) {
  if(!std::isfinite(aspect) || aspect<=0 || layout.width<=0)return false;
  const auto p=inverseRotate(frame(layout),{hit.x-layout.x,hit.y-layout.y,hit.z-layout.z});
  const float theta=3.14159265358979323846f*layout.curvature;
  u=theta>0.0001f?0.5f+std::atan2(p.x,layout.width/(2*theta)-p.z)/(2*theta):0.5f+p.x/layout.width;
  v=0.5f+p.y/(layout.width*aspect);
  return std::isfinite(u)&&std::isfinite(v)&&u>=-0.01f&&u<=1.01f&&v>=-0.01f&&v<=1.01f;
}
inline bool valid(const Matrix &m) {
  for (const auto &row : m.m) for (float value : row) if (!std::isfinite(value)) return false;
  for (int a = 0; a < 3; ++a) for (int b = 0; b < 3; ++b) {
    float dot = 0;
    for (int r = 0; r < 3; ++r) dot += m.m[r][a] * m.m[r][b];
    if (std::abs(dot - (a == b ? 1.0f : 0.0f)) > 0.01f) return false;
  }
  const float determinant = m.m[0][0]*(m.m[1][1]*m.m[2][2]-m.m[2][1]*m.m[1][2]) -
      m.m[0][1]*(m.m[1][0]*m.m[2][2]-m.m[2][0]*m.m[1][2]) +
      m.m[0][2]*(m.m[1][0]*m.m[2][1]-m.m[2][0]*m.m[1][1]);
  return determinant > 0.99f;
}
inline float yaw(const Matrix &m, float fallback) {
  if (std::hypot(m.m[0][2], m.m[2][2]) < 0.05f) return fallback;
  return std::atan2(m.m[0][2], m.m[2][2]) * 180.0f / 3.14159265358979323846f;
}

// Moving a monitor, as Steam's own windows move. With the wearer's head known (`viewer`), it goes round
// them: the hand going round the head carries the grabbed point round by the same angle (turning half
// round brings it behind them), toward or away from them brings it nearer or farther (by physicalGain),
// and up or down raises or lowers it (by planarGain). Without Grip it keeps the angle it had to them
// across and up and down, so one facing them goes on facing them: carried behind them it turns to them,
// raised or lowered it tips to aim at them, and it never rolls. Without a head, the hand's moves carry it
// in straight lines: across the grab's first ray by planarGain, along it by physicalGain, and it keeps its
// angles. Only the hand's place counts, never the wrist's aim, nor how many frames a move took.
// With Grip the controller turns it too, and it clicks into place within kLevelSnap degrees of level
// (no roll), of upright (no tip), and of facing the wearer square on; turning on past that lets it go.
class ArrangeDrag {
 public:
  static constexpr float kLevelSnap=4;
  static constexpr float kNearest=0.35f;   // metres: a hand nearer the head turns it no faster than here
  bool begin(const Matrix &controller,const Layout &layout,int64_t now,const Point *hit=nullptr,const Point *viewer=nullptr) {
    if(!valid(controller))return false;
    anchor=hit?*hit:Point{layout.x,layout.y,layout.z};
    grip=inverseRotate(frame(layout),{layout.x-anchor.x,layout.y-anchor.y,layout.z-anchor.z});
    axis=hit?Point{anchor.x-controller.m[0][3],anchor.y-controller.m[1][3],anchor.z-controller.m[2][3]}:rotate(controller,{0,0,-1});
    const float length=std::sqrt(axis.x*axis.x+axis.y*axis.y+axis.z*axis.z);
    axis=length>0.01f?Point{axis.x/length,axis.y/length,axis.z/length}:rotate(controller,{0,0,-1});
    right=rotate(frame(layout),{1,0,0});
    const float reach=std::sqrt((anchor.x-controller.m[0][3])*(anchor.x-controller.m[0][3])+(anchor.y-controller.m[1][3])*(anchor.y-controller.m[1][3])+(anchor.z-controller.m[2][3])*(anchor.z-controller.m[2][3]));
    physicalGain=std::clamp(3.f+2.f*reach,4.f,10.f);
    planarGain=std::clamp(1.f+2.f*reach,2.f,6.f);
    // Round the wearer: about the head's place now (not right under the monitor).
    around=viewer && std::isfinite(viewer->x) && std::isfinite(viewer->y) && std::isfinite(viewer->z) &&
           (anchor.x-viewer->x)*(anchor.x-viewer->x)+(anchor.z-viewer->z)*(anchor.z-viewer->z)>=0.09f;
    if(around){centre={viewer->x,0,viewer->z};eye=*viewer;}
    // Carried round the wearer from where the laser met it: it stays on the laser, as far along it.
    follow=around && hit;if(follow)aim(controller);
    turned=frame(layout);measure(layout);
    previous=controller;turnStep=0;orbitStep=0;orbit=0;since=now;held=true;wasRotating=false;return true;
  }
  void push(float metres) {
    if(!held || !std::isfinite(metres))return;
    if(follow){reach=std::clamp(reach+metres,0.3f,12.f);return;}
    if(around){
      const float dx=anchor.x-centre.x,dz=anchor.z-centre.z,radius=std::sqrt(dx*dx+dz*dz);
      const float next=std::clamp(radius+metres,0.3f,12.f);
      anchor={centre.x+dx*next/radius,anchor.y,centre.z+dz*next/radius};return;
    }
    const Point delta{anchor.x-previous.m[0][3],anchor.y-previous.m[1][3],anchor.z-previous.m[2][3]};
    const float along=delta.x*axis.x+delta.y*axis.y+delta.z*axis.z;
    const float step=std::clamp(along+metres,0.25f,12.f)-along;
    anchor={anchor.x+axis.x*step,anchor.y+axis.y*step,anchor.z+axis.z*step};
  }
  void adjust(float depth,float horizontal,float seconds,bool rotating=false) {
    if(!held || !std::isfinite(depth) || !std::isfinite(horizontal) || !std::isfinite(seconds))return;
    const float distance=std::sqrt((anchor.x-previous.m[0][3])*(anchor.x-previous.m[0][3])+(anchor.y-previous.m[1][3])*(anchor.y-previous.m[1][3])+(anchor.z-previous.m[2][3])*(anchor.z-previous.m[2][3]));
    push(depth*std::clamp(3.f+distance*4.f,4.f,16.f)*seconds);
    if(rotating)turnStep+=horizontal*100*seconds;
    else if(around){
      const float dx=anchor.x-centre.x,dz=anchor.z-centre.z,radius=std::sqrt(dx*dx+dz*dz);
      orbitStep+=horizontal*1.8f*seconds/std::max(radius,kNearest);
    }
    else {const float step=horizontal*1.8f*seconds;anchor={anchor.x+right.x*step,anchor.y+right.y*step,anchor.z+right.z*step};}
  }
  bool update(const Matrix &controller,int64_t now,Layout &layout,bool rotating=false,const Point * =nullptr) {
    if(!held || !valid(controller) || now<since || now-since>30000){held=false;return false;}
    const Point delta{controller.m[0][3]-previous.m[0][3],controller.m[1][3]-previous.m[1][3],controller.m[2][3]-previous.m[2][3]};
    if(follow && !rotating){
      // Where the laser now points, as far along it as when grabbed (the stick's push, pull and
      // round-the-head turn added). Turned with Grip, the laser swung with the wrist: taken up again.
      if(wasRotating)aim(controller);
      orbit+=orbitStep;
      const Point ray=rotate(controller,laser);
      const float px=controller.m[0][3]+ray.x*reach-centre.x,pz=controller.m[2][3]+ray.z*reach-centre.z;
      const float c=std::cos(orbit),s=std::sin(orbit);
      anchor={centre.x+px*c+pz*s,std::clamp(controller.m[1][3]+ray.y*reach,-2.f,6.f),centre.z-px*s+pz*c};
    }else if(around){
      // The hand's step: round the head (the change in its angle there, slowed for a hand held close to
      // it), toward or away from it (the change in its distance), and up or down.
      const float bx=previous.m[0][3]-centre.x,bz=previous.m[2][3]-centre.z,nx=controller.m[0][3]-centre.x,nz=controller.m[2][3]-centre.z;
      const float before=std::sqrt(bx*bx+bz*bz),after=std::sqrt(nx*nx+nz*nz);
      float step=orbitStep;
      if(before>0.01f && after>0.01f)
        step+=std::remainder(std::atan2(nx,nz)-std::atan2(bx,bz),2*3.14159265358979f)*std::min(1.f,(before+after)/2/kNearest);
      const float ax=anchor.x-centre.x,az=anchor.z-centre.z;
      const float angle=std::atan2(ax,az)+step,radius=std::clamp(std::sqrt(ax*ax+az*az)+(after-before)*physicalGain,0.3f,12.f);
      anchor={centre.x+radius*std::sin(angle),std::clamp(anchor.y+delta.y*planarGain,-2.f,6.f),centre.z+radius*std::cos(angle)};
    }else{
      const float depth=delta.x*axis.x+delta.y*axis.y+delta.z*axis.z;
      // Amplify movement perpendicular to the initial grab ray. Keep depth's
      // existing gain and clamp path, independent of wrist aim or frame count.
      const Point planar{delta.x-axis.x*depth,delta.y-axis.y*depth,delta.z-axis.z*depth};
      anchor={anchor.x+delta.x+planar.x*(planarGain-1),
              anchor.y+delta.y+planar.y*(planarGain-1),
              anchor.z+delta.z+planar.z*(planarGain-1)};
      push(depth*(physicalGain-1));
    }
    if(rotating){
      // `turned`: where the controller has turned it, before any click into place.
      turned=composeRotation(rotationDelta(controller,previous),turned);
      Layout raw=layout;angles(turned,raw);
      if(turnStep!=0){raw.yaw=std::remainder(raw.yaw+turnStep,360.f);turned=frame({0,0,0,raw.yaw,0,0,raw.pitch,raw.roll});}
      layout.yaw=raw.yaw;layout.pitch=raw.pitch;layout.roll=std::abs(raw.roll)<kLevelSnap?0:raw.roll;
      if(std::abs(raw.pitch)<kLevelSnap)layout.pitch=0;
      if(around){
        float faceYaw,facePitch;place(layout);facing(layout,faceYaw,facePitch);
        if(std::abs(std::remainder(raw.yaw-faceYaw,360.f))<kLevelSnap)layout.yaw=faceYaw;
        if(layout.pitch!=0 && std::abs(raw.pitch-facePitch)<kLevelSnap)layout.pitch=facePitch;
      }
      wasRotating=true;
    }else{
      if(wasRotating){measure(layout);turned=frame(layout);wasRotating=false;}
      if(around){
        // Facing as it did: found from where it lands, which itself moves with the turn (`grip`).
        for(int pass=0;pass<2;++pass){
          float faceYaw,facePitch;place(layout);facing(layout,faceYaw,facePitch);
          layout.yaw=std::remainder(faceYaw+yawOffset,360.f);layout.pitch=std::clamp(facePitch+pitchOffset,-89.f,89.f);
        }
        turned=frame(layout);
      }
    }
    previous=controller;turnStep=0;orbitStep=0;
    place(layout);anchor=Point{layout.x,layout.y,layout.z};
    const auto shift=rotate(frame(layout),grip);anchor={anchor.x-shift.x,anchor.y-shift.y,anchor.z-shift.z};
    return true;
  }
  bool active()const{return held;}
  void end(){held=false;}
 private:
  // Its centre for the grabbed point at `anchor` and its present angles, kept in the room.
  void place(Layout &layout)const{
    const auto shift=rotate(frame(layout),grip);
    layout.x=std::clamp(anchor.x+shift.x,-10.f,10.f);layout.y=std::clamp(anchor.y+shift.y,0.f,5.f);layout.z=std::clamp(anchor.z+shift.z,-10.f,10.f);
  }
  // The yaw and pitch that face the wearer's eyes square on from its centre.
  void facing(const Layout &layout,float &yaw,float &pitch)const{
    const float dx=eye.x-layout.x,dy=eye.y-layout.y,dz=eye.z-layout.z;
    yaw=std::atan2(dx,dz)*57.29577951308232f;pitch=std::atan2(-dy,std::max(std::hypot(dx,dz),0.01f))*57.29577951308232f;
  }
  // Its angle to the wearer now, kept while it is carried; within kLevelSnap of square on, square on.
  void measure(const Layout &layout){
    yawOffset=pitchOffset=0;
    if(!around)return;
    float faceYaw,facePitch;facing(layout,faceYaw,facePitch);
    yawOffset=std::remainder(layout.yaw-faceYaw,360.f);pitchOffset=layout.pitch-facePitch;
    if(std::abs(yawOffset)<kLevelSnap)yawOffset=0;
    if(std::abs(pitchOffset)<kLevelSnap)pitchOffset=0;
  }
  // The laser's way in the controller's own frame, and how far along it the grabbed point is.
  void aim(const Matrix &controller){
    const Point ray{anchor.x-controller.m[0][3],anchor.y-controller.m[1][3],anchor.z-controller.m[2][3]};
    const float length=std::sqrt(ray.x*ray.x+ray.y*ray.y+ray.z*ray.z);
    if(length<0.01f){laser={0,0,-1};reach=0.3f;return;}
    laser=inverseRotate(controller,{ray.x/length,ray.y/length,ray.z/length});reach=std::clamp(length,0.3f,12.f);orbit=0;
  }
  Point anchor,axis,right,grip,centre,eye,laser{0,0,-1};Matrix previous,turned;
  float physicalGain=4,planarGain=2,turnStep=0,orbitStep=0,orbit=0,reach=1,yawOffset=0,pitchOffset=0;int64_t since=0;bool held=false,around=false,follow=false,wasRotating=false;
};

inline bool resize(Layout &layout, float delta) {
  if (!std::isfinite(delta)) return false;
  const float width = std::clamp(layout.width * std::exp(std::clamp(delta, -10.0f, 10.0f)*0.10f), monitor_controls::minWidth, 8.0f);
  if (std::abs(width-layout.width) < 0.0001f) return false;
  layout.width = width; return true;
}

// Snap equal displayed heights only for nearby, similarly facing monitors.
inline bool adjacent(const Layout &a,float ar,const Layout &b,float br) {
  const auto basis=frame(a),other=frame(b);
  const Point delta=inverseRotate(basis,{b.x-a.x,b.y-a.y,b.z-a.z});
  const auto normal=inverseRotate(basis,rotate(other,{0,0,1}));
  return normal.z>0.7f && std::abs(delta.z)<0.6f &&
      std::abs(delta.x)<(a.width+b.width)/2+0.5f &&
      std::abs(delta.y)<(a.width*ar+b.width*br)/2+0.4f;
}
class SizeSnap {
 public:
  void targets(const std::vector<float> &value){choices=value;}
  void reset(){held=0;}
  float apply(float raw) {
    if(held>0) {
      if(std::any_of(choices.begin(),choices.end(),[&](float n){return std::abs(n-held)<0.001f;}) &&
          std::abs(raw-held)<std::max(0.04f,held*0.05f))return held;
      held=0;
    }
    float nearest=0,distance=100;
    for(float target:choices)if(std::isfinite(target) && target>=monitor_controls::minWidth && target<=8 &&
        std::abs(raw-target)<std::max(0.018f,target*0.02f) && std::abs(raw-target)<distance) {
      nearest=target;distance=std::abs(raw-target);
    }
    held=nearest;return nearest>0?nearest:raw;
  }
 private:std::vector<float> choices;float held=0;
};
class ResizeDrag {
 public:
  bool begin(const Matrix &controller,const Layout &layout,float ratio,float curve,int64_t now) {
    if(!valid(controller) || !std::isfinite(ratio) || ratio<=0)return false;
    snap.reset();aspect=ratio;const auto basis=frame(layout);
    right={basis.m[0][0],basis.m[1][0],basis.m[2][0]};
    up={basis.m[0][1],basis.m[1][1],basis.m[2][1]};
    forward={basis.m[0][2],basis.m[1][2],basis.m[2][2]};
    const float theta=3.14159265358979323846f*curve;
    factor=theta>0.0001f?std::sin(theta)/theta:1;
    depth=theta>0.0001f?(1-std::cos(theta))/(2*theta):0;
    anchor=apply(basis,{-layout.width*factor/2,layout.width*aspect/2,layout.width*depth});
    const Point corner=apply(basis,{layout.width*factor/2,-layout.width*aspect/2,layout.width*depth});
    const Point d{corner.x-controller.m[0][3],corner.y-controller.m[1][3],corner.z-controller.m[2][3]};
    local={controller.m[0][0]*d.x+controller.m[1][0]*d.y+controller.m[2][0]*d.z,
           controller.m[0][1]*d.x+controller.m[1][1]*d.y+controller.m[2][1]*d.z,
           controller.m[0][2]*d.x+controller.m[1][2]*d.y+controller.m[2][2]*d.z};
    since=now;held=true;return true;
  }
  bool update(const Matrix &controller,int64_t now,Layout &layout) {
    if(!held || !valid(controller) || now<since || now-since>30000){held=false;return false;}
    const auto at=apply(controller,local);const Point d{at.x-anchor.x,at.y-anchor.y,at.z-anchor.z};
    const float dx=d.x*right.x+d.y*right.y+d.z*right.z,dy=-(d.x*up.x+d.y*up.y+d.z*up.z);
    const float width=snap.apply(std::clamp((factor*dx+aspect*dy)/(factor*factor+aspect*aspect),monitor_controls::minWidth,8.0f));
    layout.width=width;
    layout.x=std::clamp(anchor.x+right.x*width*factor/2-up.x*width*aspect/2-forward.x*width*depth,-10.0f,10.0f);
    layout.y=std::clamp(anchor.y+right.y*width*factor/2-up.y*width*aspect/2-forward.y*width*depth,0.0f,5.0f);
    layout.z=std::clamp(anchor.z+right.z*width*factor/2-up.z*width*aspect/2-forward.z*width*depth,-10.0f,10.0f);
    return true;
  }
  bool active()const{return held;}
  void end(){held=false;}
 private:
  SizeSnap snap;
 public:
  void targets(const std::vector<float> &value){snap.targets(value);}
 private:
  Point anchor,local,right,up,forward;float aspect=1,factor=1,depth=0;int64_t since=0;bool held=false;
};

// Pull toward the wearer to bend, push away to flatten. Incremental clamping
// avoids a dead zone after pulling past maximum curvature.
class BendDrag {
 public:
  bool begin(const Matrix &controller,const Layout &layout,int64_t now,const Point *viewer=nullptr) {
    if(!valid(controller))return false;
    previous=apply(controller,{});const auto basis=frame(layout);
    toward={basis.m[0][2],basis.m[1][2],basis.m[2][2]};
    if(viewer){const Point d{viewer->x-previous.x,viewer->y-previous.y,viewer->z-previous.z};
      const float length=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
      if(length>0.05f)toward={d.x/length,d.y/length,d.z/length};}
    since=now;held=true;return true;
  }
  bool update(const Matrix &controller,int64_t now,Layout &layout) {
    if(!held || !valid(controller) || now<since || now-since>30000){held=false;return false;}
    const auto at=apply(controller,{});
    layout.curvature=std::clamp(layout.curvature+((at.x-previous.x)*toward.x+(at.y-previous.y)*toward.y+(at.z-previous.z)*toward.z)*3.5f,0.0f,0.35f);
    previous=at;return true;
  }
  bool active()const{return held;}
  void end(){held=false;}
 private:Point previous,toward;int64_t since=0;bool held=false;
};
} // namespace screens
