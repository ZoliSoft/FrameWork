#include "../native/monitor_tracking.hpp"
#include "../native/monitor_follow.hpp"
#include <cassert>
#include <iostream>
static bool near(double a,double b){return std::abs(a-b)<0.00001;}
int main(){
  const QJsonArray pose{QJsonArray{1,0,0,2},QJsonArray{0,1,0,1},QJsonArray{0,0,1,-3}};
  QJsonObject target{{"pose",pose},{"visible",true},{"width_m",2},{"height_m",1.125},{"curvature",0}};
  MonitorSurface s;
  assert(monitorSurface(target,1,s));assert(near(s.edge.v[0],3)&&near(s.edge.v[2],-3)&&s.radius==0);
  assert(monitorSurface(target,-1,s));assert(near(s.edge.v[0],1)&&near(s.outward.v[0],-1));
  target["curvature"]=0.2;const double theta=3.141592653589793*0.2,radius=1/theta;
  for(int side:{-1,1}){
    assert(monitorSurface(target,side,s));assert(near(s.radius,radius));
    assert(near(s.edge.v[0],2+side*radius*std::sin(theta)));
    assert(near(s.edge.v[2],-3+radius*(1-std::cos(theta))));
    assert(near(s.outward.v[0],side*std::cos(theta))&&near(s.outward.v[2],std::sin(theta)));
    double dot=0,length=0;for(int i=0;i<3;++i){dot+=(s.edge.v[i]-s.axis.v[i])*s.outward.v[i];length+=std::pow(s.edge.v[i]-s.axis.v[i],2);}
    assert(near(dot,0)&&near(std::sqrt(length),radius));
  }
  target["pose"]=QJsonArray{QJsonArray{0,0,1,2},QJsonArray{0,1,0,1},QJsonArray{-1,0,0,-3}};
  assert(monitorSurface(target,1,s));assert(near(s.edge.v[0],2+radius*(1-std::cos(theta)))&&near(s.edge.v[2],-3-radius*std::sin(theta)));
  target["visible"]=false;assert(!monitorSurface(target,1,s));target["visible"]=true;
  target["curvature"]=NAN;assert(!monitorSurface(target,1,s));target["curvature"]=0;
  target["pose"]=QJsonArray{QJsonArray{-1,0,0,0},QJsonArray{0,1,0,0},QJsonArray{0,0,1,0}};
  assert(!monitorSurface(target,1,s));
  // Bounded prediction follows movement and scaling between samples, then
  // stops on release, missing data and stale tracking.
  target={{"id","monitor-0"},{"pose",pose},{"visible",true},{"width_m",2},{"height_m",1.125},{"curvature",0.1},{"dragging",true}};
  MonitorFollow follow;follow.receive(target,1000);
  auto moved=pose;moved[0]=QJsonArray{1,0,0,2.02};target["pose"]=moved;target["width_m"]=2.02;target["height_m"]=2.02*0.5625;
  follow.receive(target,1033);auto midway=follow.sample(1049);
  assert(midway.value("pose").toArray()[0].toArray()[3].toDouble()>2.02);
  assert(midway.value("width_m").toDouble()>2.02);
  assert(near(midway.value("height_m").toDouble()/midway.value("width_m").toDouble(),0.5625));
  vr::HmdMatrix34_t predicted{};assert(monitorMatrix(midway.value("pose"),predicted));
  assert(follow.sample(1200)==target);
  target["dragging"]=false;follow.receive(target,1066);assert(follow.sample(1080)==target);
  follow.receive({},1100);assert(follow.sample(1110).isEmpty());
  std::cout<<"Flat/curved rendered edges, both sides, rotated poses and invalid geometry passed\n";
}
