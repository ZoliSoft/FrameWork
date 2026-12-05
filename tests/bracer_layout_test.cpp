#include "../native/bracer_layout.hpp"
#include "../pc/native/screens_budget.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){
  const bracer::Shape shape{.065,.36,1};
  for(double flare:{0.,.04,.10})for(int face=0;face<8;++face){
    auto cuff=shape;cuff.flare=flare;
    const bracer::Spot p{face,.17,.004};
    const auto expected=bracer::clamp(p,cuff,.03);const auto center=bracer::position(expected,cuff);
    assert(bracer::surfaceDistance(center,cuff)<1e-8);
    assert(bracer::surfaceDistance(center+bracer::normal(face)*.02,cuff)>.018);
    const auto found=bracer::project(center,cuff,.03);
    assert(found.face==face && std::abs(found.along-expected.along)<1e-8 && found.across==0);
    const auto from=center+bracer::normal(face)*.2;
    const auto hit=bracer::intersect(from,bracer::normal(face)*-1,cuff,.03);
    assert(hit && hit->face==face && std::abs(hit->along-expected.along)<1e-8 && hit->across==0);
    assert(bracer::radiusAt(cuff,0)==shape.radius && std::abs(bracer::radiusAt(cuff,shape.length)-shape.radius-flare)<1e-8);
    // A controller tip inside a transparent cuff can still place on any face.
    const auto exit=bracer::intersect({0,expected.along,0},bracer::normal(face),cuff,.03);
    assert(exit && exit->face==face && exit->across==0);
  }
  const auto miss=bracer::intersect({1,1,1},{1,0,0},shape,.03);assert(!miss);
  assert(bracer::surfaceDistance({5,5,5},shape)>5);
  assert(!bracer::free({0,.17,0},.03,shape,{{{0,.17,0},.03}}));
  assert(bracer::free({4,.17,0},.03,shape,{{{0,.17,0},.03}}));
  for(double scale:{.5,1.,2.}){auto s=shape;s.scale=scale;const auto spot=bracer::clamp({5,.2,.004},s,.03);const auto a=bracer::position(spot,s);const auto p=bracer::project(a,s,.03);assert(p.face==5 && std::abs(p.along-spot.along)<1e-8 && p.across==0);}
  // Legacy positions that collide after Large sizing are re-slotted once.
  auto large=shape;large.slotPitch=.06*1.08;
  const std::vector<bracer::Button> requested{{{0,.02,.01},.06},{{0,.06,-.01},.04},{{0,.09,0},.04}};
  const auto packed=bracer::pack(requested,large);assert(packed && packed->size()==3);
  std::vector<bracer::Button> previous;for(size_t i=0;i<packed->size();++i){
    assert((*packed)[i].across==0 && bracer::free((*packed)[i],requested[i].size,large,previous));
    previous.push_back({(*packed)[i],requested[i].size});
  }
  // A 3440x1440 game can request 120/144; additional screens never inherit it.
  std::vector<screens::RateRequest> monitors{{"main",3440,1440,120,true}};
  screens::RateBudget policy;policy.primary="main";
  assert(screens::allocateRates(monitors,policy,144)[0]==120);
  monitors[0].requested=144;assert(screens::allocateRates(monitors,policy,144)[0]==144);
  monitors[0]={"main",2560,1440,120,true};
  for(int i=0;i<6;++i)monitors.push_back({"extra"+std::to_string(i),1920,1080,144,true});
  auto rates=screens::allocateRates(monitors,policy,144);assert(rates[0]==120);
  // Secondaries keep their own limit whether or not the link was measured (no longer held at 15).
  double total=0;for(size_t i=0;i<rates.size();++i){if(i)assert(rates[i]==30);total+=double(monitors[i].width)*monitors[i].height*rates[i];}assert(total<=1600e6);
  policy.measured=true;rates=screens::allocateRates(monitors,policy,120);assert(rates[0]==120);for(size_t i=1;i<rates.size();++i)assert(rates[i]==30);
  // A 120 limit for secondaries: as much as the pixel budget leaves, shared evenly.
  policy.secondary=120;rates=screens::allocateRates(monitors,policy,120);assert(rates[0]==120);
  total=0;for(size_t i=0;i<rates.size();++i){if(i)assert(rates[i]>=60&&rates[i]<=120);total+=double(monitors[i].width)*monitors[i].height*rates[i];}assert(total<=1600e6);
  // A link Steam reports as poor: the primary at 60 at most, secondaries at 30.
  policy.degraded=true;rates=screens::allocateRates(monitors,policy,120);assert(rates[0]<=60);for(size_t i=1;i<rates.size();++i)assert(rates[i]<=30);
  policy.secondary=30;
  policy.degraded=false;monitors[0].visible=false;rates=screens::allocateRates(monitors,policy,72);assert(rates[0]==0);
  std::cout<<"bracer geometry and monitor budgets passed\n";
}
