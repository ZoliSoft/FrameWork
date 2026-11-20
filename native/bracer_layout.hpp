#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

// One octagonal cuff. All positions use unscaled metres in the cuff's own axes:
// x around a face, y down the arm, z out of face zero. Apply the same transform
// to drawing, touch tests and drop previews.
namespace bracer {
constexpr double pi=3.14159265358979323846;
struct Vec { double x=0,y=0,z=0; };
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,double s){return {a.x*s,a.y*s,a.z*s};}
inline double dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline double length(Vec a){return std::sqrt(dot(a,a));}
struct Shape { double radius=.065,length=.36,scale=1,flare=0,slotPitch=.05; };
struct Spot { int face=0; double along=0,across=0; };
inline Vec normal(int face){const double t=face*pi/4;return {std::sin(t),0,std::cos(t)};}
inline Vec tangent(int face){const double t=face*pi/4;return {std::cos(t),0,-std::sin(t)};}
inline double halfFace(const Shape &s){return s.radius*std::tan(pi/8);}
inline double radiusAt(const Shape &s,double along){return s.radius+s.flare*along/s.length;}
inline int slotCount(const Shape &s){return std::max(1,int(std::floor(s.length/s.slotPitch+1e-6)));}
inline double slotAlong(const Shape &s,int slot){return (std::clamp(slot,0,slotCount(s)-1)+.5)*s.length/slotCount(s);}
inline Spot clamp(Spot p,const Shape &s,double size){
  (void)size;
  p.face=std::clamp(p.face,0,7);
  p.along=slotAlong(s,int(std::floor(p.along/s.length*slotCount(s))));p.across=0;
  return p;
}
inline Vec position(Spot p,const Shape &s){return (normal(p.face)*radiusAt(s,p.along)+tangent(p.face)*p.across+Vec{0,p.along,0})*s.scale;}
inline double surfaceDistance(Vec at,const Shape &s){
  const auto local=at*(1/s.scale);double nearest=1e9;
  for(int face=0;face<8;++face){
    const auto n=normal(face)-Vec{0,s.flare/s.length,0};
    const auto projected=local-n*((dot(local,n)-s.radius)/dot(n,n));
    const double along=std::clamp(projected.y,0.,s.length),half=radiusAt(s,along)*std::tan(pi/8);
    const Spot closest{face,along,std::clamp(dot(projected,tangent(face)),-half,half)};
    nearest=std::min(nearest,length(at-position(closest,s)));
  }
  return nearest;
}
inline Spot project(Vec at,const Shape &s,double size){
  at=at*(1/s.scale);Spot best;double nearest=1e9;
  for(int i=0;i<8;++i){
    const auto t=tangent(i);
    const auto p=clamp({i,at.y,dot(at,t)},s,size);
    const double error=length(position(p,s)*(1/s.scale)-at);
    if(error<nearest){nearest=error;best=p;}
  }
  return best;
}
inline std::optional<Spot> intersect(Vec from,Vec direction,const Shape &s,double size){
  double nearest=1e9;std::optional<Spot> best;
  from=from*(1/s.scale);
  bool inside=from.y>=0 && from.y<=s.length;
  for(int i=0;i<8;++i)if(dot(from,normal(i))-s.flare/s.length*from.y>s.radius+1e-7)inside=false;
  for(int i=0;i<8;++i){
    const auto n=normal(i)-Vec{0,s.flare/s.length,0},t=tangent(i);const double denom=dot(direction,n);
    if(inside?denom<=1e-6:denom>=-1e-6)continue;
    const double d=(s.radius-dot(from,n))/denom;
    if(d<0 || d>=nearest)continue;
    const auto point=from+direction*d;
    if(point.y<0 || point.y>s.length || std::abs(dot(point,t))>radiusAt(s,point.y)*std::tan(pi/8))continue;
    best=clamp({i,point.y,dot(point,t)},s,size);nearest=d;
  }
  return best;
}
struct Button { Spot spot; double size=.03; };
inline bool free(Spot p,double size,const Shape &s,const std::vector<Button> &others){
  const auto c=position(p,s);
  for(const auto &b:others)if(length(c-position(b.spot,s))<(size+b.size)*s.scale*.51)return false;
  return true;
}
inline Spot defaultSpot(int index,const Shape &s){
  return {(index/slotCount(s))%8,slotAlong(s,index%slotCount(s)),0};
}
// Keep each requested rail/slot when it fits. Size or body changes move only
// conflicting buttons to the nearest free slot, including neighboring rails.
inline std::optional<std::vector<Spot>> pack(const std::vector<Button> &buttons,const Shape &s){
  std::vector<Button> placed;std::vector<Spot> result;
  for(const auto &button:buttons){
    const auto wanted=clamp(button.spot,s,button.size);auto best=wanted;double distance=1e9;bool found=false;
    if(free(wanted,button.size,s,placed)){best=wanted;found=true;}
    else for(int face=0;face<8;++face)for(int slot=0;slot<slotCount(s);++slot){
      const Spot candidate{face,slotAlong(s,slot),0};const auto error=length(position(candidate,s)-position(wanted,s));
      if(error<distance-1e-9 && free(candidate,button.size,s,placed)){distance=error;best=candidate;found=true;}
    }
    if(!found)return {};
    result.push_back(best);placed.push_back({best,button.size});
  }
  return result;
}
} // namespace bracer
