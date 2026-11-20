#pragma once
#include <algorithm>
#include <cmath>

namespace overlay_coordinates {
// Convert a world-space point on a flat/cylindrical visible surface to its UVs.
template<class Matrix> bool uv(const Matrix &pose,float w,float h,float curve,float x,float y,float z,float &u,float &v){
  if(!(w>0 && h>0))return false;
  const float delta[3]{x-pose.m[0][3],y-pose.m[1][3],z-pose.m[2][3]};float p[3]{};
  for(int c=0;c<3;++c)for(int r=0;r<3;++r)p[c]+=pose.m[r][c]*delta[r];
  const float angle=2*3.14159265358979323846f*curve;
  u=angle>0.0001f?0.5f+std::atan2(p[0],w/angle-p[2])/angle:0.5f+p[0]/w;
  v=0.5f+p[1]/h;
  return std::isfinite(u) && std::isfinite(v) && u>=-0.01f && u<=1.01f && v>=-0.01f && v<=1.01f;
}
// Texture bounds are top-left based; OpenVR mouse Y is bottom-left based.
template<class Bounds> void mouse(float u,float v,const Bounds &bounds,int w,int h,float &x,float &y){
  x=(bounds.uMin+std::clamp(u,0.f,1.f)*(bounds.uMax-bounds.uMin))*w;
  y=(1-bounds.vMin-(1-std::clamp(v,0.f,1.f))*(bounds.vMax-bounds.vMin))*h;
}
}
