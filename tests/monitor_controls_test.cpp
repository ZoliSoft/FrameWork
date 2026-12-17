#include "../pc/native/screens_attachments.hpp"
#include "../pc/native/screens_arrange.hpp"
#include <cassert>
#include <iostream>
int main(){
  ControlAttachments attachments;
  const QJsonObject panel{{"screen","monitor-0"},{"kind","panel"},{"side","right"},{"extent",0.63}};
  const QJsonObject bar{{"screen","monitor-0"},{"kind","bar"},{"side","top"},{"extent",0.15}};
  QJsonObject request{{"runtime_session_id","test-session"},{"space_revision",2},{"attachments",QJsonArray{panel,bar}}};
  attachments.update(request,"test-session",2,1000);const auto outside=attachments.insets("monitor-0",1100);
  request["panel"]=QJsonObject{{"open",true},{"screen","monitor-0"}};
  attachments.update(request,"test-session",2,1000);
  assert(attachments.openPanel(1100)=="monitor-0" && attachments.openPanel(1751).isEmpty());
  request["panel"]=QJsonObject{{"open",false},{"screen","monitor-0"}};attachments.update(request,"test-session",2,1000);
  assert(attachments.openPanel(1100).isEmpty());request.remove("panel");
  assert(std::abs(outside.right-0.63f)<0.0001f && std::abs(outside.top-0.15f)<0.0001f && outside.left==0);
  for(float curve:{0.f,0.15f,0.35f})for(float pitch:{-75.f,0.f,80.f}){
    screens::Layout layout{1,1.5f,-2,25,2,curve,pitch,20};const auto basis=screens::frame(layout);
    // The button row sits below the monitor, clear of its bottom edge and of the resize corner,
    // and stays there whatever is docked on top.
    for(int part:{0,2,5,6}){
      const auto control=monitor_controls::pose(basis,2,1.125f,curve,part,outside);
      const auto bare=monitor_controls::pose(basis,2,1.125f,curve,part);
      const auto local=screens::inverseRotate(basis,{control.m[0][3]-layout.x,control.m[1][3]-layout.y,control.m[2][3]-layout.z});
      assert(local.y+monitor_controls::height(part)/2<-1.125f/2-0.04f);
      assert(local.y+monitor_controls::height(0)*88/128/2<-1.125f/2-0.0375f-0.02f);
      for(int r=0;r<3;++r)for(int c=0;c<4;++c)assert(control.m[r][c]==bare.m[r][c]);
    }
    const float headerCurve=monitor_controls::headerCurve(2,curve),headerRadius=monitor_controls::headerRadius(2,curve);
    assert(headerCurve<=0.35f);
    if(curve>0)assert(headerCurve>0);
    for(int part:{2,5,6}){
      const auto control=monitor_controls::pose(basis,2,1.125f,curve,part,outside);
      const auto local=screens::inverseRotate(basis,{control.m[0][3]-layout.x,control.m[1][3]-layout.y,control.m[2][3]-layout.z});
      const float arc=part==2?monitor_controls::lockOffset:part==5?-monitor_controls::lockOffset:monitor_controls::lockOffset+0.12f;
      assert(std::abs(local.x-(headerRadius?headerRadius*std::sin(arc/headerRadius):arc))<0.0001f);
      assert(std::abs(local.z-(0.05f+(headerRadius?headerRadius*(1-std::cos(arc/headerRadius)):0)))<0.0001f);
    }
    for(int part:{1,4}){
      const auto control=monitor_controls::pose(basis,2,1.125f,curve,part,outside);
      const auto local=screens::inverseRotate(basis,{control.m[0][3]-layout.x,control.m[1][3]-layout.y,control.m[2][3]-layout.z});
      const float radius=curve?1/(float(M_PI)*curve):0,turn=radius?(1+0.63f+0.055f)/radius:0;
      assert(std::abs(local.x-(radius?radius*std::sin(turn):1.685f))<0.0001f);
    }
  }
  assert(attachments.insets("monitor-0",1751).right==0);
  request["space_revision"]=3;bool rejected=false;
  try{attachments.update(request,"test-session",2,1100);}catch(...){rejected=true;}
  assert(rejected && attachments.insets("monitor-0",1150).right>0.6f);
  request["space_revision"]=2;request["attachments"]=QJsonArray{panel,panel};rejected=false;
  try{attachments.update(request,"test-session",2,1100);}catch(...){rejected=true;}assert(rejected);
  request["attachments"]=QJsonArray{};attachments.update(request,"test-session",2,1200);assert(attachments.insets("monitor-0",1201).right==0);
  const QJsonObject unknown{{"known",false},{"grip",false}},held{{"known",true},{"grip",true}},up{{"known",true},{"grip",false}};
  QJsonObject physical{{"frame_session","frame-session"},{"sample_id",1},{"pc_clock_ms",2000},{"hands",QJsonObject{{"left",unknown},{"right",held}}}};
  request["controller_input"]=physical;attachments.update(request,"test-session",2,2010);
  assert(!attachments.grip.read(0,2020).known && attachments.grip.read(1,2020).grip);
  // A duplicate sample may not change state or extend its clock-bound lease.
  physical["pc_clock_ms"]=2300;physical["hands"]=QJsonObject{{"left",unknown},{"right",up}};
  request["controller_input"]=physical;attachments.update(request,"test-session",2,2310);
  assert(attachments.grip.read(1,2320).grip && !attachments.grip.read(1,2501).known);
  physical["sample_id"]=2;physical["pc_clock_ms"]=2000;request["controller_input"]=physical;
  attachments.update(request,"test-session",2,3000);assert(!attachments.grip.read(1,3000).known);
  physical["pc_clock_ms"]=3010;physical["hands"]=QJsonObject{{"left",unknown},{"right",held}};request["controller_input"]=physical;
  attachments.update(request,"test-session",2,3020);assert(attachments.grip.read(1,3020).grip);
  auto malformed=physical;malformed["sample_id"]=true;request["controller_input"]=malformed;rejected=false;
  try{attachments.update(request,"test-session",2,3030);}catch(...){rejected=true;}assert(rejected && attachments.grip.read(1,3030).grip);
  request.remove("controller_input");attachments.update(request,"test-session",2,3040);assert(!attachments.grip.read(1,3040).known);
  physical["sample_id"]=3;physical["pc_clock_ms"]=3040;
  const QJsonObject pointer{{"known",true},{"grip",true},{"trigger_known",true},{"trigger",true},{"stick",QJsonArray{0.2,-0.7}},{"ui_distance",1.4}};
  physical["hands"]=QJsonObject{{"left",unknown},{"right",pointer}};request["controller_input"]=physical;
  // The Bracers' dock points: kept as sent (in each hand's space), and only well-formed ones.
  {QJsonArray pose;for(int i=0;i<12;++i)pose.append(i%5==0?1.0:i==7?0.2:0.0);
    request["bracers"]=QJsonObject{{"left",QJsonArray{QJsonObject{{"spot","panel"},{"base",true},{"pose",pose}},
      QJsonObject{{"spot","outer"},{"base",false},{"pose",pose}}}}};
    attachments.update(request,"test-session",2,3035);
    assert(attachments.spots.size()==2 && attachments.spots[0].side=="left" && attachments.spots[0].base && std::abs(attachments.spots[0].pose.m[1][3]-0.2f)<1e-6f);
    auto bad=pose;bad[3]=5;request["bracers"]=QJsonObject{{"right",QJsonArray{QJsonObject{{"spot","panel"},{"base",true},{"pose",bad}}}}};rejected=false;
    try{attachments.update(request,"test-session",2,3036);}catch(...){rejected=true;}assert(rejected && attachments.spots.size()==2);
    request.remove("bracers");attachments.clear();assert(attachments.spots.size()==2);}
  attachments.update(request,"test-session",2,3040);const auto input=attachments.grip.read(1,3050);
  assert(input.grip && input.triggerKnown && input.trigger && input.stickKnown && std::abs(input.uiDistance-1.4)<0.001f);
  auto hit=[](float metres,bool locked=false){return monitor_controls::headerPart(monitor_controls::headerPixelsWidth*(0.5f+metres/monitor_controls::width(0)),64,locked);};
  assert(hit(-0.13f)==8 && hit(0)==0 && hit(0.63f)==9 && hit(0.56f)==-1 && hit(0.63f,true)==9 && hit(-0.13f,true)==-1);
  // Keyboard (FrameWork's keyboard typing on the PC), between the link and FrameWork, locked or not.
  assert(hit(monitor_controls::keyboardOffset)==13 && hit(monitor_controls::keyboardOffset,true)==13 && monitor_controls::headerPart(13));
  assert(hit(monitor_controls::lockOffset+0.12f)==6 && hit(0.44f)==-1);
  // Opacity, beside the eye, locked or not.
  assert(hit(-monitor_controls::opacityOffset)==12 && hit(-monitor_controls::opacityOffset,true)==12 && monitor_controls::headerPart(12));
  // Docked: Undock beside the lock, locked or not; never on a monitor in the room.
  auto docked=[](float metres,bool locked){return monitor_controls::headerPart(monitor_controls::headerPixelsWidth*(0.5f+metres/monitor_controls::width(0)),64,locked,true);};
  assert(docked(monitor_controls::undockOffset,false)==11 && docked(monitor_controls::undockOffset,true)==11 && hit(monitor_controls::undockOffset)==-1);
  assert(docked(monitor_controls::lockOffset,true)==2 && docked(0,false)==0);
  // A small docked monitor's controls shrink with it, and on a Bracer sit over it, clear of the hand.
  {
    const float w=0.35f,h=w*0.5625f,scale=monitor_controls::carriedScale(w);
    assert(scale<0.35f && scale>=0.3f && monitor_controls::carriedScale(2.4f)==monitor_controls::roomScale && monitor_controls::roomScale<1);
    // The lock can sit just inside a corner instead of in the row (per monitor, `lock_place`).
    monitor_controls::Header<screens::Matrix> header;header.pose=screens::frame(screens::Layout{0,0,0,0,2,0,0,0});header.width=2;header.height=1.125f;
    const auto row=monitor_controls::headerPose(header,2);assert(row.m[1][3]<-0.5f);
    header.lock=monitor_controls::LockTopLeft;const auto corner=monitor_controls::headerPose(header,2);
    assert(corner.m[0][3]<-0.9f && corner.m[0][3]>-1 && corner.m[1][3]>0.5f && corner.m[1][3]<0.5625f);
    header.lock=monitor_controls::LockBottomRight;const auto other=monitor_controls::headerPose(header,2);
    assert(other.m[0][3]>0.9f && other.m[1][3]<-0.5f && other.m[1][3]>-0.5625f);
    screens::Layout layout{0,0,0,0,w,0,0,0};const auto basis=screens::frame(layout);
    for(int part:{0,2,5,6}){
      const auto over=monitor_controls::pose(basis,w,h,0,part,{},scale,true);
      const auto under=monitor_controls::pose(basis,w,h,0,part,{},scale,false);
      assert(over.m[1][3]>h/2 && over.m[1][3]<h/2+0.05f && under.m[1][3]<-h/2);
      assert(std::abs(over.m[0][3])<w*1.1f);
    }
  }
  attachments.clear();assert(!attachments.grip.read(1,3041).known);
  std::cout<<"Outside controls, matched hit geometry, attachment expiry and origin binding passed\n";
}
