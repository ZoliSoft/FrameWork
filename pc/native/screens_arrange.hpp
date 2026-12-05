#pragma once
#include "../../native/monitor_controls.hpp"
#include <algorithm>
#include <cmath>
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

// Trigger carries the grabbed point; only Grip permits yaw/pitch/roll changes.
class ArrangeDrag {
 public:
  bool begin(const Matrix &controller,const Layout &layout,int64_t now,const Point *hit=nullptr,const Point * =nullptr) {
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
    previous=controller;turnStep=0;since=now;held=true;return true;
  }
  void push(float metres) {
    if(!held || !std::isfinite(metres))return;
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
    else {const float step=horizontal*1.8f*seconds;anchor={anchor.x+right.x*step,anchor.y+right.y*step,anchor.z+right.z*step};}
  }
  bool update(const Matrix &controller,int64_t now,Layout &layout,bool rotating=false,const Point * =nullptr) {
    if(!held || !valid(controller) || now<since || now-since>30000){held=false;return false;}
    const Point delta{controller.m[0][3]-previous.m[0][3],controller.m[1][3]-previous.m[1][3],controller.m[2][3]-previous.m[2][3]};
    const float depth=delta.x*axis.x+delta.y*axis.y+delta.z*axis.z;
    // Amplify movement perpendicular to the initial grab ray. Keep depth's
    // existing gain and clamp path, independent of wrist aim or frame count.
    const Point planar{delta.x-axis.x*depth,delta.y-axis.y*depth,delta.z-axis.z*depth};
    anchor={anchor.x+delta.x+planar.x*(planarGain-1),
            anchor.y+delta.y+planar.y*(planarGain-1),
            anchor.z+delta.z+planar.z*(planarGain-1)};
    push(depth*(physicalGain-1));
    if(rotating){angles(composeRotation(rotationDelta(controller,previous),frame(layout)),layout);layout.yaw=std::remainder(layout.yaw+turnStep,360.f);}
    previous=controller;turnStep=0;
    const auto shift=rotate(frame(layout),grip);
    layout.x=std::clamp(anchor.x+shift.x,-10.f,10.f);layout.y=std::clamp(anchor.y+shift.y,0.f,5.f);layout.z=std::clamp(anchor.z+shift.z,-10.f,10.f);anchor={layout.x-shift.x,layout.y-shift.y,layout.z-shift.z};return true;
  }
  bool active()const{return held;}
  void end(){held=false;}
 private:
  Point anchor,axis,right,grip;Matrix previous;
  float physicalGain=4,planarGain=2,turnStep=0;int64_t since=0;bool held=false;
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
