#pragma once
#include <array>
#include <cstdint>
#include <string>

// Headset physical input arrives on the existing authenticated monitor channel.
// It is role-based (PC and Frame device indices differ), session-bound and leased.
class ScreensGripRelay {
 public:
  struct Hand {bool known=false,grip=false,triggerKnown=false,trigger=false,stickKnown=false;float stickX=0,stickY=0,uiDistance=0;};
  void update(const std::string &source,uint64_t sequence,const std::array<Hand,2> &value,int64_t now,int64_t reference){
    if(reference>now || now-reference>500)return;
    if(source==session && have && sequence<=sample)return;
    session=source;sample=sequence;hands=value;at=now;expires=reference+500;have=true;valid=true;
  }
  Hand read(int hand,int64_t now)const {
    return valid && now>=at && now<=expires && hand>=0 && hand<2?hands[hand]:Hand{};
  }
  void invalidate(){hands={};valid=false;}
  void clear(){invalidate();session.clear();sample=0;at=0;have=false;}
 private:
  std::array<Hand,2> hands{};std::string session;
  uint64_t sample=0;int64_t at=0,expires=0;bool have=false,valid=false;
};
