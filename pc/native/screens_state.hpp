#pragma once
#include "screens_config.hpp"
#include "screens_links.hpp"
#include <QSet>

inline screens::Links readLinks(){
  QFile file(stateDir()+"/screens_links.json");if(!file.exists())return {};
  if(QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size()>8192)throw std::runtime_error("invalid monitor links file");
  const auto doc=QJsonDocument::fromJson(file.readAll());
  if(!doc.isObject() || doc.object().value("schema_version").toInt()!=1 || !doc.object().value("edges").isArray())throw std::runtime_error("invalid monitor links");
  screens::Links links;
  for(const auto &v:doc.object().value("edges").toArray()){
    const auto a=v.toArray();if(a.size()!=2 && a.size()!=4)throw std::runtime_error("invalid monitor link edge");
    for(const auto &id:QJsonArray{a[0],a[1]})if(!QRegularExpression("^monitor-([0-9]|[12][0-9]|3[01])$").match(id.toString()).hasMatch())throw std::runtime_error("invalid linked monitor identity");
    links.emplace_back(a[0].toString().toStdString(),a[1].toString().toStdString(),a.size()==4?a[2].toInt():1,a.size()==4?float(a[3].toDouble(NAN)):0);
  }
  if(!screens::validLinks(links))throw std::runtime_error("monitor links must form non-overlapping chains");
  return links;
}
inline void writeLinks(const screens::Links &links){
  if(!screens::validLinks(links))throw std::runtime_error("invalid monitor links");
  QJsonArray edges;for(const auto &e:links){QJsonArray edge{QString::fromStdString(e.first),QString::fromStdString(e.second)};if(e.axis==2){edge.append(e.axis);edge.append(e.bend);}edges.append(edge);}
  QSaveFile file(stateDir()+"/screens_links.json");const auto bytes=QJsonDocument(QJsonObject{{"schema_version",1},{"edges",edges}}).toJson();
  if(QFileInfo(file).isSymLink() || !file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner) || file.write(bytes)!=bytes.size() || !file.commit())throw std::runtime_error("could not save monitor links");
}
struct ScreensTheme {
  uint32_t rest=0x8793a2,active=0xa675ff,blue=0x30b9ff;
  void read(){
    QFile file(stateDir()+"/screens_theme.json");
    if(QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size()>1024)return;
    const auto o=QJsonDocument::fromJson(file.readAll()).object();
    const auto a=o.value("inactive").toString(),b=o.value("accent").toString();
    const QRegularExpression color("^#[0-9a-fA-F]{6}$");
    if(o.value("schema_version").toInt()!=1 || !color.match(a).hasMatch() || !color.match(b).hasMatch())return;
    rest=a.mid(1).toUInt(nullptr,16);active=b.mid(1).toUInt(nullptr,16);
    const auto c=o.value("blue").toString();if(color.match(c).hasMatch())blue=c.mid(1).toUInt(nullptr,16);
  }
};

// Capture sources explicitly removed from the VR workspace. Managed virtual
// sessions are recreated only by Add and do not need persistent exclusions.
inline QSet<QString> readRemovedSources(){
  QFile file(stateDir()+"/screens_removed.json");if(!file.exists())return {};
  if(QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size()>16384)throw std::runtime_error("Invalid removed monitor sources");
  const auto doc=QJsonDocument::fromJson(file.readAll());if(!doc.isArray() || doc.array().size()>32)throw std::runtime_error("Invalid removed monitor sources");
  QSet<QString> out;for(const auto &v:doc.array()){const auto id=v.toString();if(id.isEmpty() || id.size()>256)throw std::runtime_error("Invalid removed source identity");out.insert(id);}return out;
}
inline void writeRemovedSources(const QSet<QString> &sources){
  QJsonArray values;for(const auto &id:sources)values.append(id);
  QSaveFile file(stateDir()+"/screens_removed.json");const auto bytes=QJsonDocument(values).toJson();
  if(QFileInfo(file).isSymLink() || !file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner) || file.write(bytes)!=bytes.size() || !file.commit())throw std::runtime_error("Could not save removed monitor sources");
}
