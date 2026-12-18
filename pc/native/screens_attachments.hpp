#pragma once
#include "screens_config.hpp"
#include "../../native/monitor_controls.hpp"
#include "screens_grip.hpp"

// Where a monitor can dock on a Bracer (from the Frame): in that hand's controller space; `base`:
// the point is the middle of the monitor's bottom edge, else its middle.
struct BracerSpot { QString side,spot; bool base=false; screens::Matrix pose; };

// Session-bound UI dimensions from the paired Frame, never remote VR handles.
class ControlAttachments {
 public:
  ScreensGripRelay grip;
  // The Bracers' dock points, kept until the Frame says otherwise (they change only with its fit).
  std::vector<BracerSpot> spots;
  void update(const QJsonObject &o,const QString &session,qint64 revision,qint64 now){
    if(o.value("runtime_session_id").toString()!=session || !o.value("space_revision").isDouble() || o.value("space_revision").toDouble(-1)!=double(revision))throw std::runtime_error("Monitor attachment origin changed");
    const auto value=o.value("attachments");if(!value.isArray() || value.toArray().size()>2)throw std::runtime_error("Invalid attachment list");
    QJsonArray clean;std::set<QString> kinds;
    for(const auto &v:value.toArray()){
      if(!v.isObject())throw std::runtime_error("Invalid attachment");
      const auto a=v.toObject();const auto id=a.value("screen").toString(),side=a.value("side").toString(),kind=a.value("kind").toString();
      const double extent=a.value("extent").toDouble(NAN);
      if(!QRegularExpression("^monitor-([0-9]|[12][0-9]|3[01])$").match(id).hasMatch() ||
          (side!="left" && side!="right" && side!="top") || (kind!="panel" && kind!="bar") ||
          !kinds.insert(kind).second || (kind=="bar" && side!="top") || !std::isfinite(extent) || extent<0 || extent>4)throw std::runtime_error("Invalid attachment dimensions");
      clean.append(a);
    }
    std::array<ScreensGripRelay::Hand,2> hands{};QString source;double sequence=0,reference=0;
    if(o.contains("controller_input")){
      const auto input=o.value("controller_input").toObject();source=input.value("frame_session").toString();sequence=input.value("sample_id").toDouble(-1);reference=input.value("pc_clock_ms").toDouble(-1);
      const auto values=input.value("hands").toObject();
      if(input.size()!=4 || !QRegularExpression("^[a-zA-Z0-9_-]{8,64}$").match(source).hasMatch() ||
          !std::isfinite(sequence) || sequence<0 || sequence>9007199254740992.0 || sequence!=std::floor(sequence) || values.size()!=2 ||
          !std::isfinite(reference) || reference<0 || reference>9007199254740992.0 || reference!=std::floor(reference))
        throw std::runtime_error("Invalid headset Grip sample");
      for(int i=0;i<2;++i){const auto h=values.value(i?"right":"left").toObject();
        if((h.size()!=2 && h.size()!=5 && h.size()!=6) || !h.value("known").isBool() || !h.value("grip").isBool() || (h.value("grip").toBool() && !h.value("known").toBool()))throw std::runtime_error("Invalid headset Grip state");
        hands[i]={h.value("known").toBool(),h.value("grip").toBool()};
        if(h.size()>=5){auto &hand=hands[i];
          if(!h.value("trigger_known").isBool() || !h.value("trigger").isBool() || (h.value("trigger").toBool() && !h.value("trigger_known").toBool()))throw std::runtime_error("Invalid headset Trigger state");
          if(h.contains("ui_distance") && !h.value("ui_distance").isNull()){
            const auto d=h.value("ui_distance").toDouble(NAN);if(!std::isfinite(d) || d<0.001 || d>6)throw std::runtime_error("Invalid headset UI distance");hand.uiDistance=d;}
          hand.triggerKnown=h.value("trigger_known").toBool();hand.trigger=h.value("trigger").toBool();
          if(!h.value("stick").isNull()){const auto stick=h.value("stick").toArray();
            if(stick.size()!=2)throw std::runtime_error("Invalid headset joystick");
            for(const auto &v:stick)if(!v.isDouble() || !std::isfinite(v.toDouble()) || std::abs(v.toDouble())>1)throw std::runtime_error("Invalid headset joystick");
            hand.stickKnown=true;hand.stickX=stick[0].toDouble();hand.stickY=stick[1].toDouble();}
        }}
    }
    const auto panel=o.value("panel").toObject();
    if(o.contains("panel") && (panel.size()!=2 || !panel.value("open").isBool() ||
        (!panel.value("screen").isNull() && (!panel.value("screen").isString() || !QRegularExpression("^monitor-([0-9]|[12][0-9]|3[01])$").match(panel.value("screen").toString()).hasMatch()))))throw std::runtime_error("Invalid monitor panel state");
    dockScreen=panel.value("screen").toString();
    panelScreen=panel.value("open").toBool()?dockScreen:QString();
    if(o.contains("bracers")){
      if(!o.value("bracers").isObject())throw std::runtime_error("Invalid Bracer dock points");
      const auto sides=o.value("bracers").toObject();std::vector<BracerSpot> next;
      for(auto it=sides.begin();it!=sides.end();++it){
        if((it.key()!="left" && it.key()!="right") || !it.value().isArray() || it.value().toArray().size()>3)throw std::runtime_error("Invalid Bracer dock points");
        for(const auto &v:it.value().toArray()){
          const auto p=v.toObject();const auto pose=p.value("pose").toArray();const auto name=p.value("spot").toString();
          if(!v.isObject() || p.size()!=3 || (name!="panel" && name!="outer" && name!="inner") || !p.value("base").isBool() || pose.size()!=12)
            throw std::runtime_error("Invalid Bracer dock point");
          BracerSpot spot{it.key(),name,p.value("base").toBool(),{}};
          for(int i=0;i<12;++i){const double n=pose[i].toDouble(NAN);if(!std::isfinite(n) || std::abs(n)>2)throw std::runtime_error("Invalid Bracer dock point");spot.pose.m[i/4][i%4]=float(n);}
          next.push_back(spot);
        }
      }
      spots=next;
    }
    attachments=clean;at=now;
    if(source.isEmpty())grip.invalidate();else grip.update(source.toStdString(),uint64_t(sequence),hands,now,int64_t(reference));
  }
  monitor_controls::Insets insets(const QString &screen,qint64 now)const{
    monitor_controls::Insets out;if(now<at || now-at>750)return out;
    for(const auto &v:attachments){const auto a=v.toObject();if(a.value("screen").toString()!=screen)continue;
      const float extent=a.value("extent").toDouble();const auto side=a.value("side").toString();
      if(side=="top")out.top+=extent;else if(side=="left")out.left=std::max(out.left,extent);else out.right=std::max(out.right,extent);
    }
    return out;
  }
  QString openPanel(qint64 now)const{return now>=at && now-at<=750?panelScreen:QString();}
  // The monitor the Panel is docked to, open or closed: its FrameWork button stays while locked.
  QString dockedPanel(qint64 now)const{return now>=at && now-at<=750?dockScreen:QString();}
  void clear(){attachments={};at=0;panelScreen.clear();dockScreen.clear();grip.clear();}  // spots stay: they're in each hand's own space
 private:QJsonArray attachments;QString panelScreen,dockScreen;qint64 at=0;
};
