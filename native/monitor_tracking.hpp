#pragma once
#include <openvr.h>
#include <QJsonObject>
#include <QJsonArray>
#include <cmath>

inline bool monitorMatrix(const QJsonValue &value,vr::HmdMatrix34_t &matrix) {
  const auto rows=value.toArray();if(rows.size()!=3)return false;
  for(int r=0;r<3;++r){const auto row=rows[r].toArray();if(row.size()!=4)return false;
    for(int c=0;c<4;++c){const double v=row[c].toDouble(NAN);if(!std::isfinite(v)||std::abs(v)>(c==3?100:1.001))return false;matrix.m[r][c]=v;}}
  for(int a=0;a<3;++a)for(int b=0;b<3;++b){double dot=0;for(int r=0;r<3;++r)dot+=matrix.m[r][a]*matrix.m[r][b];if(std::abs(dot-(a==b?1:0))>0.003)return false;}
  const auto &m=matrix.m;
  const double det=m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])-m[0][1]*(m[1][0]*m[2][2]-m[1][2]*m[2][0])+m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
  if(det<0.997)return false;
  return true;
}

struct MonitorSurface {
  vr::HmdMatrix34_t pose{};
  vr::HmdVector3_t edge{},outward{},up{},axis{};
  float width=0,height=0,radius=0;
};
// OpenVR curvature is a fraction of a full circle across the overlay width.
// Return its rendered edge and outward tangent, so attachments continue the
// same cylinder rather than docking to the nominal flat plane.
inline bool monitorSurface(const QJsonObject &target,int side,MonitorSurface &out) {
  if(!target.value("visible").toBool() || !monitorMatrix(target.value("pose"),out.pose))return false;
  const double w=target.value("width_m").toDouble(),h=target.value("height_m").toDouble();
  const double curve=target.value("curvature").toDouble(-1);
  if(!(w>=0.3 && w<=8 && h>=0.01 && h<=20 && curve>=0 && curve<=0.35))return false;
  out.width=w;out.height=h;side=side<0?-1:1;
  const double theta=3.141592653589793*curve;
  out.radius=theta>0.0001?w/(2*theta):0;
  const double x=out.radius?side*out.radius*std::sin(theta):side*w/2;
  const double z=out.radius?out.radius*(1-std::cos(theta)):0;
  for(int r=0;r<3;++r){const auto *m=out.pose.m[r];
    out.edge.v[r]=m[3]+m[0]*x+m[2]*z;
    out.outward.v[r]=m[0]*side*std::cos(theta)+m[2]*std::sin(theta);
    out.up.v[r]=m[1];out.axis.v[r]=m[3]+m[2]*out.radius;
  }
  return true;
}

inline QJsonObject monitorTracking(vr::IVRSystem *system,const QString &session,qint64 revision) {
  QJsonObject out{{"session",session},{"revision",revision},{"still",false}};
  if(!system)return out;
  vr::TrackedDevicePose_t poses[vr::k_unMaxTrackedDeviceCount]{};
  system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding,0,poses,vr::k_unMaxTrackedDeviceCount);
  auto put=[&](const char *name,vr::TrackedDeviceIndex_t index) {
    if(index>=vr::k_unMaxTrackedDeviceCount || !poses[index].bPoseIsValid || !poses[index].bDeviceIsConnected)return;
    const auto &p=poses[index];QJsonArray matrix;
    for(int r=0;r<3;++r){QJsonArray row;for(int c=0;c<4;++c){if(!std::isfinite(p.mDeviceToAbsoluteTracking.m[r][c]))return;row.append(p.mDeviceToAbsoluteTracking.m[r][c]);}matrix.append(row);}
    out[name]=matrix;
  };
  put("head",vr::k_unTrackedDeviceIndex_Hmd);
  put("left",system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_LeftHand));
  put("right",system->GetTrackedDeviceIndexForControllerRole(vr::TrackedControllerRole_RightHand));
  const auto &head=poses[vr::k_unTrackedDeviceIndex_Hmd];double speed=0,turn=0;
  for(int i=0;i<3;++i){speed+=head.vVelocity.v[i]*head.vVelocity.v[i];turn+=head.vAngularVelocity.v[i]*head.vAngularVelocity.v[i];}
  out["still"]=out.contains("head") && speed<0.0064 && turn<0.04;
  return out;
}
