#pragma once
#include "monitor_tracking.hpp"
#include <algorithm>

// Extrapolate only during a controller grab, for at most 40 ms / 8 cm.
// This fills network sample intervals without delaying the newest sample.
// Stale data, tracking changes and a released grab immediately stop prediction.
class MonitorFollow {
 public:
  void receive(const QJsonObject &next,qint64 now){
    previous=(next.value("id")==current.value("id") && now-at>=5 && now-at<=150)?current:QJsonObject{};
    interval=now-at;current=next;at=now;
  }
  QJsonObject sample(qint64 now)const{
    if(previous.isEmpty() || !current.value("dragging").toBool() || now<at || now-at>80 || interval<=0)return current;
    vr::HmdMatrix34_t a{},b{};
    if(!monitorMatrix(previous.value("pose"),a) || !monitorMatrix(current.value("pose"),b))return current;
    float factor=float(std::min<qint64>(now-at+10,40))/interval;
    float distance=0,rotation=0;
    for(int r=0;r<3;++r){distance+=std::pow(b.m[r][3]-a.m[r][3],2);for(int c=0;c<3;++c)rotation+=std::pow(b.m[r][c]-a.m[r][c],2);}
    if(distance>0.25f || rotation>0.15f)return current; // discontinuity/recenter
    if(distance>0)factor=std::min(factor,0.08f/std::sqrt(distance));
    if(rotation>0)factor=std::min(factor,0.12f/std::sqrt(rotation));
    vr::HmdMatrix34_t m=b;
    for(int r=0;r<3;++r)for(int c=0;c<4;++c)m.m[r][c]+=factor*(b.m[r][c]-a.m[r][c]);
    auto normalize=[&](int c){float length=0;for(int r=0;r<3;++r)length+=m.m[r][c]*m.m[r][c];length=std::sqrt(length);for(int r=0;r<3;++r)m.m[r][c]/=length;};
    normalize(0);float dot=0;for(int r=0;r<3;++r)dot+=m.m[r][0]*m.m[r][1];
    for(int r=0;r<3;++r)m.m[r][1]-=dot*m.m[r][0];
    normalize(1);
    for(int r=0;r<3;++r)m.m[r][2]=m.m[(r+1)%3][0]*m.m[(r+2)%3][1]-m.m[(r+2)%3][0]*m.m[(r+1)%3][1];
    QJsonArray pose;for(const auto &r:m.m)pose.append(QJsonArray{r[0],r[1],r[2],r[3]});
    auto out=current;out["pose"]=pose;
    const double w=current.value("width_m").toDouble(),before=previous.value("width_m").toDouble();
    const double width=std::clamp(w+std::clamp(double(factor)*(w-before),-w*0.06,w*0.06),0.3,8.0);
    out["width_m"]=width;out["height_m"]=current.value("height_m").toDouble()*width/w;
    const double curve=std::clamp(current.value("curvature").toDouble()+std::clamp(double(factor)*(current.value("curvature").toDouble()-previous.value("curvature").toDouble()),-0.02,0.02),0.0,0.35);
    out["curvature"]=curve;out["attachment_support"]=curve>0?"cylinder-v1":"flat-v1";
    return out;
  }
 private:
  QJsonObject current,previous;qint64 at=0,interval=0;
};
