#pragma once
#include "screens_arrange.hpp"
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

// Monitors are saved in SteamVR's standing space, so they stay where they were put for as long as
// the playspace is the same one. When it is not (a new room setup, a reset or recentred origin, a
// different universe), the saved coordinates no longer mean anything to the wearer, so the whole
// arrangement is carried, unchanged in its own shape, to where the wearer now stands and looks.
namespace screens {
// Where the wearer stood: eye position and heading, as the yaw of a monitor facing them.
struct Viewer {float x=0,y=1.6f,z=0,yaw=0;};
// The playspace: SteamVR's tracking universe and its standing origin within raw tracking.
struct Space {uint64_t universe=0;float x=0,z=0,yaw=0;};

constexpr float kDegrees=180/3.14159265358979323846f;
inline bool sameSpace(const Space &a,const Space &b) {
  return a.universe==b.universe && std::hypot(a.x-b.x,a.z-b.z)<0.5f && std::abs(std::remainder(a.yaw-b.yaw,360.f))<20;
}
inline std::optional<Space> space(const Matrix &rawToStanding,uint64_t universe) {
  if(!valid(rawToStanding))return std::nullopt;
  return Space{universe,rawToStanding.m[0][3],rawToStanding.m[2][3],yaw(rawToStanding,0)};
}
// The headset looks along its -Z; a monitor facing it has the headset's yaw. Looking straight up
// or down gives no heading, so no viewer.
inline std::optional<Viewer> viewer(const Matrix &head) {
  if(!valid(head) || std::hypot(head.m[0][2],head.m[2][2])<0.2f)return std::nullopt;
  return Viewer{head.m[0][3],head.m[1][3],head.m[2][3],yaw(head,0)};
}
// Where someone would stand to use the monitor (or row middle) an arrangement is built around: at
// its centre of curvature when curved, otherwise a comfortable distance for its width; eyes a
// little above its centre. Used when no viewer was recorded, and to bring monitors into view.
inline float viewingDistance(const Layout &l) {
  const float t=3.14159265358979323846f*l.curvature;
  return t>0.0001f?std::clamp(l.width/(2*t),0.6f,3.f):std::clamp(0.75f*l.width,1.2f,3.f);
}
inline Viewer facing(const Layout &l) {
  const float r=l.yaw/kDegrees,d=viewingDistance(l);
  return {l.x+d*std::sin(r),l.y+0.1f,l.z+d*std::cos(r),l.yaw};
}
// The same place relative to the wearer: turned by the change in heading around them, moved with
// them, and raised or lowered with their eyes (sitting rather than standing).
inline Layout carry(Layout l,const Viewer &from,const Viewer &to) {
  const float turn=std::remainder(to.yaw-from.yaw,360.f),r=turn/kDegrees,c=std::cos(r),s=std::sin(r);
  const float px=l.x-from.x,pz=l.z-from.z;
  l.x=std::clamp(to.x+c*px+s*pz,-10.f,10.f);
  l.z=std::clamp(to.z-s*px+c*pz,-10.f,10.f);
  l.y=std::clamp(l.y+to.y-from.y,0.f,5.f);
  l.yaw=std::remainder(l.yaw+turn,360.f);
  return l;
}
// A newly added monitor: upright, facing the wearer, in front of them, or as close beside that as
// leaves the monitors already shown uncovered (alternating right and left).
inline Layout inView(const Viewer &v,Layout l,float aspect,const std::vector<std::pair<Layout,float>> &shown) {
  if(!std::isfinite(aspect) || aspect<=0)aspect=0.5625f;
  const float distance=viewingDistance(l),half=std::atan(l.width/2/distance);
  const float step=2*half+0.05f,height=l.width*aspect;
  auto bearing=[&](const Layout &o){return std::atan2(-(o.x-v.x),-(o.z-v.z))*kDegrees;};
  l.pitch=l.roll=0;l.y=std::clamp(v.y-0.15f,0.f,5.f);
  for(int k=0;k<9;++k){
    const int rank=(k+1)/2;
    const float offset=(k%2?1.f:-1.f)*float(rank)*step,yaw=std::remainder(v.yaw-offset*kDegrees,360.f);
    const bool covered=std::any_of(shown.begin(),shown.end(),[&](const auto &item){
      const auto &o=item.first;const float d=std::hypot(o.x-v.x,o.z-v.z);
      if(d<0.05f)return true;
      const float apart=std::abs(std::remainder(bearing(o)-yaw,360.f))/kDegrees;
      return apart<half+std::atan(o.width/2/d)+0.02f && std::abs(o.y-l.y)<(height+o.width*item.second)/2;
    });
    if(covered && k<8)continue;
    const float r=(covered?v.yaw:yaw)/kDegrees;
    l.yaw=covered?v.yaw:yaw;l.x=std::clamp(v.x-distance*std::sin(r),-10.f,10.f);l.z=std::clamp(v.z-distance*std::cos(r),-10.f,10.f);
    return l;
  }
  return l;
}
} // namespace screens
