#include "../pc/native/screens_source.hpp"
#include <algorithm>
#include <cassert>

int main() {
  ScreenSource a,b;a.node=10;b.node=20;
  a.portalId=b.portalId="duplicate";a.mappingId="DP-1";b.mappingId="DP-2";
  std::vector<ScreenSource> sources{a,b};identifyScreenSources(sources);
  assert(sources[0].identity=="DP-1" && sources[1].identity=="DP-2");
  std::reverse(sources.begin(),sources.end());identifyScreenSources(sources);
  assert(sources[0].identity=="DP-2" && sources[1].identity=="DP-1");
  a.portalId="";a.mappingId="DP-1";b.portalId="";b.mappingId="";a.size=b.size=std::pair<int,int>{3440,1440};
  sources={a,b};identifyScreenSources(sources);
  assert(sources[0].identity=="DP-1" && sources[1].identity=="desktop-area:3440x1440");
  std::reverse(sources.begin(),sources.end());identifyScreenSources(sources);
  assert(sources[0].identity=="desktop-area:3440x1440" && sources[1].identity=="DP-1");
  a.mappingId="";a.position={{-1920,0}};b.position={{0,0}};
  sources={a,b};identifyScreenSources(sources);
  assert(sources[0].identity=="desktop-position:-1920,0" && sources[1].identity=="desktop-position:0,0");
  a=ScreenSource{};b=ScreenSource{};a.node=10;b.node=20;
  sources={a};identifyScreenSources(sources);assert(sources[0].identity=="single-monitor");
  sources={a,b};bool rejected=false;
  try{identifyScreenSources(sources);}catch(const std::runtime_error &){rejected=true;}
  assert(rejected); // No invented order-based persistent identity.
  a.portalId="same";b.portalId="same";a.size=b.size=std::pair<int,int>{1920,1080};
  sources={a,b};rejected=false;
  try{identifyScreenSources(sources);}catch(const std::runtime_error &){rejected=true;}
  assert(rejected);
  a=ScreenSource{};a.node=10;a.mappingId="DP-3";a.position={{0,0}};a.size={{3440,1440}};
  b=ScreenSource{};b.node=20;b.type=4;b.mappingId="Virtual-1";b.size={{2560,1440}};
  sources={a,b};identifyScreenSources(sources);
  assert(sources[0].identity=="DP-3" && sources[1].identity=="Virtual-1");
  std::reverse(sources.begin(),sources.end());identifyScreenSources(sources);
  assert(sources[0].identity=="Virtual-1" && sources[1].identity=="DP-3");
  a.type=2;sources={a};rejected=false;
  try{identifyScreenSources(sources);}catch(const std::runtime_error &e){rejected=std::string(e.what()).find("unsupported source type")!=std::string::npos;}
  assert(rejected);
}
