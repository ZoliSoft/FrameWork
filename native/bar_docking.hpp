#pragma once
#include <QJsonObject>
#include <openvr.h>

// Detaching the inline bar is a new release at the Panel, never a restore of
// the bar's old room/monitor pose. Keep the anchor until its page has a size.
struct BarPanelRelease {
  bool pending=false;
  vr::HmdMatrix34_t anchor{};
  float panelHeight=0;bool attached=false;
  template<class Pose> void begin(const Pose &panel){
    anchor=panel.transform();panelHeight=panel.heightMeters();attached=panel.attached();pending=true;
  }
  template<class Pose> void apply(Pose &bar,float width,float height){
    auto at=anchor;
    const float y=panelHeight/2+(attached?0.012f+height/2:-height/2);
    for(int r=0;r<3;++r)at.m[r][3]+=anchor.m[r][1]*y;
    bar.flatten();bar.placeAt(at,width,height);pending=false;
  }
};

// A detached Command Bar keeps one rendering surface whether free or docked.
// Releasing a dock binding never restores a different saved/world placement.
struct BarDockBinding {
  bool monitor=false,steam=false;
  int position=-1;
  QJsonObject target;
  void detach(){monitor=false;steam=false;position=-1;target={};}
  bool available(bool monitorFresh,bool steamPresent)const{return monitor?monitorFresh:steam?steamPresent:true;}
  static bool ownPage(bool detached){return detached;}
  template<class Pose,class Point> bool beginMove(Pose &pose,unsigned device,Point point){
    if(!pose.beginGrab("move",device,point))return false;
    detach();return true;
  }
};
