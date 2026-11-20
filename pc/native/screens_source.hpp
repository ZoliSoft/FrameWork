#pragma once
#include <QString>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

struct ScreenSource {
  uint32_t node=0, type=1;
  uint64_t serial=0;
  QString portalId, mappingId, identity, identityMethod;
  std::optional<std::pair<int,int>> position, size, logicalSize;
};

// Portal id/mapping_id are optional. KDE also offers a whole-desktop stream
// with size but neither ID nor position. Never use transient node IDs or array
// order for saved placement, and reject ambiguous candidates across the entire
// selection before binding anything to a saved slot.
inline void identifyScreenSources(std::vector<ScreenSource> &sources) {
  using Counts=std::map<QString,int>;
  auto valid=[](const QString &s){return !s.isEmpty() && s.size()<=256 && !s.contains(QChar(0));};
  auto position=[](const ScreenSource &s){return s.position ? QString(s.type==4 ? "virtual-position:%1,%2" : "desktop-position:%1,%2").arg(s.position->first).arg(s.position->second) : QString();};
  auto size=[](const ScreenSource &s){return s.size && s.size->first>0 && s.size->second>0 ?
      QString(s.type==4 ? "virtual-area:%1x%2" : "desktop-area:%1x%2").arg(s.size->first).arg(s.size->second) : QString();};
  for(auto &s:sources) {
    if(!s.node)throw std::runtime_error("portal returned an invalid PipeWire capture node");
    if(s.type!=1 && s.type!=4)throw std::runtime_error("portal returned an unsupported source type; choose physical or virtual monitors in the sharing dialog");
    s.identity.clear();s.identityMethod.clear();
  }
  std::set<QString> used;
  auto assign=[&](auto candidate,const char *method) {
    Counts counts;
    for(const auto &s:sources)if(s.identity.isEmpty() && valid(candidate(s)))++counts[candidate(s)];
    for(auto &s:sources) {
      const QString key=candidate(s);
      if(s.identity.isEmpty() && valid(key) && counts[key]==1 && !used.count(key)) {
        s.identity=key;s.identityMethod=method;used.insert(key);
      }
    }
  };
  assign([](const auto &s){return s.portalId;},"portal-id");
  assign([](const auto &s){return s.mappingId;},"output-name");
  assign(position,"desktop-position");
  // Compare size only among sources still unidentified. On a one-display KDE
  // desktop the named monitor and unnamed whole-workspace stream have the same
  // size, but remain distinguishable by their different identity methods.
  assign(size,"desktop-size");
  for(auto &s:sources) {
    if(s.identity.isEmpty() && sources.size()==1){s.identity=s.type==4 ? "single-virtual-monitor" : "single-monitor";s.identityMethod="single-monitor";}
    if(s.identity.isEmpty())throw std::runtime_error("selected monitor sources have ambiguous metadata; choose individual physical monitors instead of overlapping desktop/region sources");
  }
}
