#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace screens {
struct RateRequest {std::string id;uint32_t width=1920,height=1080;int requested=30;bool visible=true;};
struct RateBudget {
  double megapixels=1600;int secondary=30;bool degraded=false,measured=false;
  std::string primary;
};
// Pixel work is a local capture/upload budget, never an estimate of compressed
// Wi-Fi traffic. The transport's independently measured Mbps ceiling is enforced
// on Steam's encoder settings through the helper's existing VR connection.
inline std::vector<int> allocateRates(const std::vector<RateRequest> &requests,RateBudget budget,int refresh){
  std::vector<int> rates(requests.size());if(requests.empty())return rates;
  refresh=std::clamp(refresh,1,144);
  size_t primary=requests.size();
  for(size_t i=0;i<requests.size();++i)if(requests[i].visible && (primary==requests.size() || requests[i].id==budget.primary)){
    primary=i;if(requests[i].id==budget.primary)break;
  }
  if(primary==requests.size())return rates;
  const auto pixels=[&](size_t i){return double(std::max(1u,requests[i].width))*std::max(1u,requests[i].height);};
  double remaining=std::clamp(budget.megapixels,100.,4000.)*1e6;
  const int desired=std::min({std::max(1,requests[primary].requested),refresh,budget.degraded?60:144});
  rates[primary]=std::min(desired,int(remaining/pixels(primary)));remaining-=rates[primary]*pixels(primary);
  // Each secondary gets its own limit. Only a link Steam reports as poor lowers it: monitors are
  // drawn into the headset's frames, so how often they change barely moves the stream's bitrate
  // (Steam's encoder holds that); an unmeasured link is no reason to hold them at 15.
  const int secondary=budget.degraded?std::min(30,std::max(1,budget.secondary)):std::clamp(budget.secondary,1,144);
  double demand=0;
  for(size_t i=0;i<requests.size();++i)if(i!=primary && requests[i].visible){rates[i]=std::min({std::max(1,requests[i].requested),refresh,secondary});demand+=rates[i]*pixels(i);}
  if(demand>remaining && demand>0){const double scale=std::max(0.,remaining)/demand;for(size_t i=0;i<requests.size();++i)if(i!=primary)rates[i]=int(std::floor(rates[i]*scale));}
  return rates;
}
} // namespace screens
