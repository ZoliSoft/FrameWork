#pragma once
#include "screens_arrange.hpp"
#include <string>
#include <set>
#include <utility>

namespace screens {
struct LinkedScreen {std::string id;Layout layout;float aspect=0.5625f;bool visible=true,locked=false;};
struct Link {std::string first,second;int axis=1;float bend=0;
  Link(std::string a,std::string b,int axis=1,float bend=0):first(std::move(a)),second(std::move(b)),axis(axis),bend(bend){}
};
using Links=std::vector<Link>; // first left/below, second right/above
inline int index(const std::vector<LinkedScreen> &nodes,const std::string &id){
  for(size_t i=0;i<nodes.size();++i)if(nodes[i].id==id)return int(i);
  return -1;
}
inline std::string neighbor(const Links &links,const std::string &id,int side){
  for(const auto &edge:links)if(edge.axis==std::abs(side) && (side<0?edge.second:edge.first)==id)return side<0?edge.first:edge.second;
  return {};
}
inline std::set<std::string> component(const Links &links,const std::string &id){
  std::set<std::string> result{id};bool changed=true;
  while(changed){changed=false;for(const auto &e:links)if(result.count(e.first)||result.count(e.second)){
    changed|=result.insert(e.first).second;changed|=result.insert(e.second).second;}}
  return result;
}
inline bool validLinks(const Links &links){
  if(links.size()>31)return false;
  Links seen;
  for(const auto &e:links){if(e.first==e.second || (e.axis!=1 && e.axis!=2) || !std::isfinite(e.bend) || e.bend<0 || e.bend>60 || !neighbor(seen,e.first,e.axis).empty() || !neighbor(seen,e.second,-e.axis).empty() || component(seen,e.first).count(e.second))return false;seen.push_back(e);}
  return true;
}
inline Layout beside(const Layout &a,const Layout &b,int side,float curvePerMeter){
  Layout out=b;out.curvature=curvePerMeter*b.width;
  const float radius=curvePerMeter>0.0001f?1/(2*float(M_PI)*curvePerMeter):0;
  const float distance=(a.width+b.width)/2,angle=radius?side*distance/radius:0;
  const Point local{radius?radius*std::sin(angle):side*distance,0,radius?radius*(1-std::cos(angle)):0};
  const auto base=frame(a);const auto at=apply(base,local);
  Layout turn;turn.yaw=-angle*180/float(M_PI);
  angles(composeRotation(base,frame(turn)),out);out.x=at.x;out.y=at.y;out.z=at.z;return out;
}
// Exact edge alignment used to assemble the dome before centering its rim.
inline Layout stacked(const LinkedScreen &a,const LinkedScreen &b,int side,float degrees,float curvePerMeter){
  Layout out=b.layout;out.curvature=curvePerMeter*out.width;
  const float angle=(side>0?1:-1)*degrees*float(M_PI)/180;
  Layout turn;turn.pitch=angle*180/float(M_PI);
  const auto base=frame(a.layout),rotation=composeRotation(base,frame(turn));
  const float ah=a.layout.width*a.aspect/2,bh=b.layout.width*b.aspect/2,sign=side>0?1.f:-1.f;
  const auto seam=apply(base,{0,sign*ah,0}),offset=rotate(rotation,{0,sign*bh,0});
  out.x=seam.x+offset.x;out.y=seam.y+offset.y;out.z=seam.z+offset.z;angles(rotation,out);return out;
}
inline Matrix rigidCompose(const Matrix &a,const Matrix &b){Matrix out=composeRotation(a,b);const auto p=apply(a,{b.m[0][3],b.m[1][3],b.m[2][3]});out.m[0][3]=p.x;out.m[1][3]=p.y;out.m[2][3]=p.z;return out;}
inline Matrix rigidInverse(const Matrix &a){Matrix out;for(int r=0;r<3;++r)for(int c=0;c<3;++c)out.m[r][c]=a.m[c][r];const auto p=inverseRotate(a,{-a.m[0][3],-a.m[1][3],-a.m[2][3]});out.m[0][3]=p.x;out.m[1][3]=p.y;out.m[2][3]=p.z;return out;}
inline Point normalized(Point p,Point fallback){const float n=std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);return n>0.00001f?Point{p.x/n,p.y/n,p.z/n}:fallback;}
inline Point crossPoint(Point a,Point b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
// Build the linked shell, then find its central plane and outer-rim bounds.
// Changing bend preserves this central frame, rather than pinning one row and
// pulling a shared seam toward the viewer. Moving/rotating still follows the
// grabbed monitor, and every explicitly linked center edge remains closed.
inline bool reflow(std::vector<LinkedScreen> &nodes,const Links &links,const std::string &anchor,const Matrix *center=nullptr,Matrix *measuredCenter=nullptr){
  const int root=index(nodes,anchor);if(root<0)return false;
  auto next=nodes;const auto group=component(links,anchor);const auto original=frame(nodes[root].layout);
  bool vertical=false;for(const auto &e:links)if(e.axis==2 && group.count(e.first))vertical=true;
  float bend=nodes[root].layout.curvature/nodes[root].layout.width;
  for(const auto &n:nodes)if(group.count(n.id))bend=std::min(bend,0.35f/n.layout.width);
  if(vertical){auto &l=next[root].layout;l.x=l.y=l.z=l.yaw=l.pitch=l.roll=0;}
  next[root].layout.curvature=bend*next[root].layout.width;
  std::vector<std::string> queue{anchor};std::set<std::string> visited{anchor};
  for(size_t cursor=0;cursor<queue.size();++cursor){const auto id=queue[cursor];
    for(int side:{-1,1,-2,2}){const auto other=neighbor(links,id,side);if(other.empty() || visited.count(other))continue;
      const int a=index(next,id),b=index(next,other);if(a<0 || b<0)return false;
      if(std::abs(side)==1)next[b].layout=beside(next[a].layout,next[b].layout,side,bend);
      else {float angle=0;for(const auto &e:links)if(e.axis==2 && ((e.first==id && e.second==other)||(e.second==id && e.first==other)))angle=e.bend;
        next[b].layout=stacked(next[a],next[b],side,angle,bend);}
      visited.insert(other);queue.push_back(other);
    }}
  if(vertical){
    Point normal{},up{};
    for(const auto &node:next)if(group.count(node.id)){const auto m=frame(node.layout);const float weight=node.layout.width*node.layout.width*node.aspect;
      for(int r=0;r<3;++r){float *n=r==0?&normal.x:r==1?&normal.y:&normal.z,*u=r==0?&up.x:r==1?&up.y:&up.z;*n+=m.m[r][2]*weight;*u+=m.m[r][1]*weight;}}
    normal=normalized(normal,{0,0,1});auto across=normalized(crossPoint(up,normal),{1,0,0});up=normalized(crossPoint(normal,across),{0,1,0});
    Matrix middle{{{across.x,up.x,normal.x,0},{across.y,up.y,normal.y,0},{across.z,up.z,normal.z,0}}};
    Point low{INFINITY,INFINITY,INFINITY},high{-INFINITY,-INFINITY,-INFINITY};
    for(const auto &node:next)if(group.count(node.id)){const auto m=frame(node.layout);const float h=node.layout.width*node.aspect,t=float(M_PI)*node.layout.curvature,r=t>0.0001f?node.layout.width/(2*t):0;
      // Depth from each row's centre line only, so bending the rows sideways leaves the middle
      // column where it is (recurve); width and height from the whole outline.
      for(float u:{-1.f,0.f,1.f})for(float v:{-1.f,1.f}){const auto p=inverseRotate(middle,apply(m,{r?r*std::sin(t*u):u*node.layout.width/2,v*h/2,r?r*(1-std::cos(t*u)):0}));
        low.x=std::min(low.x,p.x);low.y=std::min(low.y,p.y);high.x=std::max(high.x,p.x);high.y=std::max(high.y,p.y);
        if(u==0){low.z=std::min(low.z,p.z);high.z=std::max(high.z,p.z);}}}
    const auto origin=rotate(middle,{(low.x+high.x)/2,(low.y+high.y)/2,(low.z+high.z)/2});middle.m[0][3]=origin.x;middle.m[1][3]=origin.y;middle.m[2][3]=origin.z;
    const auto canonicalRoot=rigidCompose(rigidInverse(middle),frame(next[root].layout));
    const auto placement=center?*center:rigidCompose(original,rigidInverse(canonicalRoot));
    if(measuredCenter)*measuredCenter=placement;
    for(auto &node:next)if(group.count(node.id)){const auto pose=rigidCompose(placement,rigidCompose(rigidInverse(middle),frame(node.layout)));
      angles(pose,node.layout);node.layout.x=pose.m[0][3];node.layout.y=pose.m[1][3];node.layout.z=pose.m[2][3];}
  }else if(measuredCenter)*measuredCenter=original;
  for(const auto &n:next)if(group.count(n.id) && (std::abs(n.layout.x)>10 || n.layout.y<0 || n.layout.y>5 || std::abs(n.layout.z)>10))return false;
  nodes=std::move(next);return true;
}
// The middle of the row holding `id`: the point halfway along its curved length, turned as the
// surface is there. One monitor's middle is its own centre.
inline bool rowMiddle(const std::vector<LinkedScreen> &nodes,const Links &links,const std::string &id,Matrix &out){
  auto first=id;std::set<std::string> seen;
  while(seen.insert(first).second){auto left=neighbor(links,first,-1);if(left.empty())break;first=left;}
  std::vector<int> order;seen.clear();
  for(auto at=first;!at.empty() && seen.insert(at).second;at=neighbor(links,at,1)){const int i=index(nodes,at);if(i<0)return false;order.push_back(i);}
  float along=0;for(int i:order)along+=nodes[i].layout.width/2;
  for(size_t k=0;k<order.size();++k){const auto &l=nodes[order[k]].layout;
    if(along>l.width && k+1<order.size()){along-=l.width;continue;}
    const float s=along-l.width/2,t=float(M_PI)*l.curvature,r=t>0.0001f?l.width/(2*t):0,angle=r?s/r:0;
    Layout turn;turn.yaw=-angle*180/float(M_PI);
    const auto base=frame(l);out=composeRotation(base,frame(turn));
    const auto at=apply(base,{r?r*std::sin(angle):s,0,r?r*(1-std::cos(angle)):0});
    out.m[0][3]=at.x;out.m[1][3]=at.y;out.m[2][3]=at.z;return true;
  }
  return false;
}
// Bend a monitor or its linked group to `curvature` (on `id`) around its middle: both ends come
// toward the wearer equally and the middle stays where it is, whichever end's handle is pulled.
// A row keeps the point halfway along it; a stack keeps reflow's measured centre.
inline bool recurve(std::vector<LinkedScreen> &nodes,const Links &links,const std::string &id,float curvature){
  const int root=index(nodes,id);if(root<0 || !std::isfinite(curvature))return false;
  const auto group=component(links,id);bool vertical=false;
  for(const auto &e:links)if(e.axis==2 && group.count(e.first))vertical=true;
  auto next=nodes;next[root].layout.curvature=std::clamp(curvature,0.f,0.35f);
  if(vertical){
    auto measured=nodes;Matrix middle;
    if(!reflow(measured,links,id,nullptr,&middle) || !reflow(next,links,id,&middle))return false;
    nodes=std::move(next);return true;
  }
  Matrix before,after;
  if(!rowMiddle(nodes,links,id,before) || !reflow(next,links,id) || !rowMiddle(next,links,id,after))return false;
  const auto shift=rigidCompose(before,rigidInverse(after));
  for(auto &node:next)if(group.count(node.id)){const auto pose=rigidCompose(shift,frame(node.layout));
    angles(pose,node.layout);node.layout.x=pose.m[0][3];node.layout.y=pose.m[1][3];node.layout.z=pose.m[2][3];}
  for(const auto &n:next)if(group.count(n.id) && (std::abs(n.layout.x)>10 || n.layout.y<0 || n.layout.y>5 || std::abs(n.layout.z)>10))return false;
  nodes=std::move(next);return true;
}
inline Point edgePoint(const Layout &l,int side){
  const float t=float(M_PI)*l.curvature,r=t>0.0001f?l.width/(2*t):0;
  return apply(frame(l),{r?side*r*std::sin(t):side*l.width/2,0,r?r*(1-std::cos(t)):0});
}
struct LinkCandidate {int target=-1,side=0;float distance=0.18f;};
struct GroupHeader {std::string owner;Layout layout;float height=0;};
// The group's one button row goes under its lowest row of monitors.
inline GroupHeader groupHeader(const std::vector<LinkedScreen> &nodes,const Links &links,const std::string &id){
  auto bottom=id;const auto group=component(links,id);
  for(const auto &n:nodes)if(group.count(n.id) && n.visible){const int current=index(nodes,bottom);if(current<0 || n.layout.y-n.layout.width*n.aspect/2<nodes[current].layout.y-nodes[current].layout.width*nodes[current].aspect/2-0.02f)bottom=n.id;}
  auto first=bottom;std::set<std::string> seen;
  while(seen.insert(first).second){auto left=neighbor(links,first,-1);if(left.empty())break;first=left;}
  std::vector<int> order;seen.clear();auto at=first;
  while(!at.empty() && seen.insert(at).second){int i=index(nodes,at);if(i>=0 && nodes[i].visible)order.push_back(i);at=neighbor(links,at,1);}
  if(order.empty()){const int i=index(nodes,id);if(i>=0)order.push_back(i);else return {};}
  const auto &host=nodes[order[(order.size()-1)/2]];GroupHeader out{host.id,host.layout,0};
  for(int i:order)out.height=std::max(out.height,nodes[i].layout.width*nodes[i].aspect);
  if(order.size()%2){out.layout=nodes[order[order.size()/2]].layout;return out;}
  const auto &left=nodes[order.front()].layout;float span=0;for(int i:order)span+=nodes[i].layout.width;
  const float along=(span-left.width)/2,r=left.curvature>0.0001f?left.width/(2*float(M_PI)*left.curvature):0;
  const float angle=r?along/r:0;const auto base=frame(left);
  const auto center=apply(base,{r?r*std::sin(angle):along,0,r?r*(1-std::cos(angle)):0});
  Layout turn;turn.yaw=-angle*180/float(M_PI);angles(composeRotation(base,frame(turn)),out.layout);
  out.layout.x=center.x;out.layout.y=center.y;out.layout.z=center.z;out.layout.width=span;
  out.layout.curvature=r?span/(2*float(M_PI)*r):0;return out;
}
inline LinkCandidate nearest(const std::vector<LinkedScreen> &nodes,const Links &links,const std::string &id){
  LinkCandidate best;const int selected=index(nodes,id);if(selected<0)return best;
  const auto group=component(links,id);const auto &a=nodes[selected];
  if(!a.visible || a.locked)return best;
  for(size_t j=0;j<nodes.size();++j){const auto &b=nodes[j];if(group.count(b.id)||!b.visible)continue;
    for(int side:{-1,1,-2,2}){
      if(!neighbor(links,a.id,side).empty() || !neighbor(links,b.id,-side).empty())continue;
      const auto p=std::abs(side)==1?edgePoint(a.layout,side):apply(frame(a.layout),{0,(side>0?1:-1)*a.layout.width*a.aspect/2,0});
      const auto q=std::abs(side)==1?edgePoint(b.layout,-side):apply(frame(b.layout),{0,(side>0?-1:1)*b.layout.width*b.aspect/2,0});
      const float d=std::sqrt((p.x-q.x)*(p.x-q.x)+(p.y-q.y)*(p.y-q.y)+(p.z-q.z)*(p.z-q.z));
      const auto af=frame(a.layout),bf=frame(b.layout);
      const auto up=inverseRotate(af,rotate(bf,{0,1,0}));
      Layout at,bt;if(std::abs(side)==1){at.yaw=-side*180*a.layout.curvature;bt.yaw=side*180*b.layout.curvature;}
      const auto normal=inverseRotate(composeRotation(af,frame(at)),rotate(composeRotation(bf,frame(bt)),{0,0,1}));
      if(d<best.distance && up.y>0.94f && normal.z>0.82f)best={int(j),side,d};
    }}
  return best;
}
// Alignment on release does not modify the link graph. Linking is an explicit action.
inline bool snapEdges(std::vector<LinkedScreen> &nodes,const Links &links,const std::string &id){
  const auto candidate=nearest(nodes,links,id);const int moving=index(nodes,id);
  if(candidate.target<0 || moving<0)return false;
  const auto &target=nodes[candidate.target].layout;
  auto next=nodes;
  next[moving].layout=std::abs(candidate.side)==1?beside(target,next[moving].layout,-candidate.side,target.curvature/target.width):stacked(nodes[candidate.target],next[moving],-candidate.side,0,target.curvature/target.width);
  if(!reflow(next,links,id))return false;
  nodes=std::move(next);return true;
}
} // namespace screens
