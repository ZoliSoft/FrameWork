#pragma once
#include <algorithm>
#include <cmath>

// Physical control geometry shared by the PC controls and Frame attachments. The button row
// (opacity, hide, add, move, undock, lock, remove, link, keyboard, FrameWork) sits below a monitor or its linked group, clear
// of the Panel and Command Bar, which dock above, beside or across the top.
namespace monitor_controls {
constexpr float bottomOffset=0.11f,lockOffset=0.25f;
constexpr int headerPixelsWidth=1536,headerPixelsHeight=128;
constexpr float sideClearance=0,topClearance=0;
// The controls' size in the room (1: the size they were drawn for), and the narrowest a monitor goes.
constexpr float roomScale=0.7f,minWidth=0.15f;
// Where a monitor's lock goes: in the button row, or just inside one of its corners.
enum LockPlace {LockInRow=0,LockTopLeft=1,LockTopRight=2,LockBottomLeft=3,LockBottomRight=4};
struct Insets {float left=0,right=0,top=0;};
// `scale` shrinks the controls with a small carried monitor; `above` puts the row over it (on a
// Bracer, clear of the hand underneath); `carried` adds Undock beside the lock; `lock`: a LockPlace.
template<class Matrix> struct Header {Matrix pose;float width=2,height=1.125f,curvature=0;bool enabled=true;float scale=roomScale;bool above=false,carried=false;int lock=LockInRow;};
// The controls' size for a monitor `w` wide: room size in the room; carried, in step with the
// monitor (a 35 cm Bracer monitor gets controls about a third the size).
inline float carriedScale(float w){return std::clamp(w/1.8f*roomScale,0.3f,roomScale);}
constexpr float undockOffset=0.13f,opacityOffset=0.5f,keyboardOffset=0.5f;
constexpr float width(int part){return part==0?1.44f:part==2?0.09f:0.075f;}
constexpr float height(int part){return part==0?0.12f:(part==3||part==4)?0.075f*96/64:width(part);}
constexpr bool headerPart(int part){return part==0 || part==2 || part==5 || part==6 || part==8 || part==9 || part==10 || part==12 || part==13;}
inline float headerRadius(float w,float curve,float scale=1){return curve>0.0001f?std::max(w/(2*3.14159265358979323846f*curve),width(0)*scale/(2*3.14159265358979323846f*0.35f)):0;}
inline float headerCurve(float w,float curve,float scale=1){const float r=headerRadius(w,curve,scale);return r?std::clamp(width(0)*scale/(2*3.14159265358979323846f*r),0.f,0.35f):0;}
// Which header button (x, y) in its texture's pixels is on; the same at any scale.
inline int headerPart(float x,float y,bool locked,bool carried=false){
  const float local=(x/headerPixelsWidth-0.5f)*width(0);
  if(y<0 || y>headerPixelsHeight || x<0 || x>headerPixelsWidth)return -1;
  if(std::abs(local+0.37f)<0.05f)return 10;
  if(std::abs(local+opacityOffset)<0.05f)return 12;
  if(std::abs(local-0.63f)<0.05f)return 9;
  if(std::abs(local-keyboardOffset)<0.05f)return 13;
  if(carried && std::abs(local-undockOffset)<0.045f)return 11;
  if(!locked && std::abs(local+0.13f)<0.045f)return 8;
  if(std::abs(local-lockOffset)<0.06f)return 2;
  if(!locked && std::abs(local+lockOffset)<0.06f)return 5;
  if(!locked && std::abs(local-lockOffset-0.12f)<0.06f)return 6;
  return !locked && std::abs(local)<0.055f?0:-1;
}
// `monitor` moved by (x, y, z) in its own space and turned `angle` about its up axis.
template<class Matrix> Matrix at(const Matrix &monitor,float x,float y,float z,float angle) {
  auto out=monitor;const float c=std::cos(angle),s=std::sin(angle);
  for(int r=0;r<3;++r){
    out.m[r][3]+=monitor.m[r][0]*x+monitor.m[r][1]*y+monitor.m[r][2]*z;
    out.m[r][0]=monitor.m[r][0]*c-monitor.m[r][2]*s;
    out.m[r][2]=monitor.m[r][0]*s+monitor.m[r][2]*c;
  }
  return out;
}
template<class Matrix> Matrix pose(const Matrix &monitor,float w,float h,float curve,int part,Insets outside={},float scale=1,bool above=false) {
  const float theta=3.14159265358979323846f*curve;
  const float radius=theta>0.0001f?w/(2*theta):0;
  float x=0,y=above?h/2+bottomOffset*scale:-h/2-bottomOffset*scale,z=0.05f*scale,angle=0;
  if(part==1 || part==3 || part==4){
    const int side=part==3?-1:1;
    const float extension=side<0?outside.left:outside.right;
    const float along=w/2+extension+(extension>0?0.055f:part==1?0:0.035f)*scale;
    const float turn=radius?along/radius:0;
    x=radius?side*radius*std::sin(turn):side*along;
    z=(radius?radius*(1-std::cos(turn)):0)+0.025f;
    y=part==1?-h/2:0;angle=-side*turn;
  }
  if(part==2 || part==5 || part==6){
    const float offset=(part==2?lockOffset:part==5?-lockOffset:lockOffset+0.12f)*scale;
    const float r=headerRadius(w,curve,scale),turn=r?offset/r:0;
    x=r?r*std::sin(turn):offset;z+=r?r*(1-std::cos(turn)):0;angle=-turn;
  }
  return at(monitor,x,y,z,angle);
}
// The lock just inside a corner (`place` a LockPlace other than LockInRow), on the bend.
template<class Matrix> Matrix lockPose(const Matrix &monitor,float w,float h,float curve,int place,float scale=1) {
  const int side=place==LockTopLeft || place==LockBottomLeft?-1:1;
  const float up=place==LockTopLeft || place==LockTopRight?1.f:-1.f,inset=0.085f*scale;
  const float theta=3.14159265358979323846f*curve,radius=theta>0.0001f?w/(2*theta):0;
  const float along=std::max(w/2-inset,0.f),turn=radius?along/radius:0;
  const float x=radius?side*radius*std::sin(turn):side*along,z=(radius?radius*(1-std::cos(turn)):0)+0.02f*scale;
  return at(monitor,x,up*std::max(h/2-inset,0.f),z,-side*turn);
}
// A control's place under a monitor's (or its linked group's) header.
template<class Matrix> Matrix headerPose(const Header<Matrix> &h,int part) {
  if(part==2 && h.lock!=LockInRow)return lockPose(h.pose,h.width,h.height,h.curvature,h.lock,h.scale);
  return pose(h.pose,h.width,h.height,h.curvature,part,{},h.scale,h.above);
}
}
