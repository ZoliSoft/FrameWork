#include "../pc/native/screens_arrange.hpp"
#include "../pc/native/screens_links.hpp"
#include <cassert>
#include <iostream>
#include <limits>

int main() {
  // A distant monitor should move promptly in every screen-plane direction,
  // without adding depth motion or needing a long controller sweep.
  for(const screens::Point step:std::vector<screens::Point>{{.1f,0,0},{-.1f,0,0},{0,.1f,0},{0,-.1f,0}}){
    screens::ArrangeDrag move;screens::Layout screen;screen.z=-2;
    screens::Matrix controller;controller.m[1][3]=screen.y;
    const screens::Point hit{screen.x,screen.y,screen.z};
    assert(move.begin(controller,screen,100,&hit));
    controller.m[0][3]+=step.x;controller.m[1][3]+=step.y;
    assert(move.update(controller,101,screen));
    assert(std::abs(screen.x-5*step.x)<.0001f && std::abs(screen.y-1.4f-5*step.y)<.0001f);
    assert(std::abs(screen.z+2)<.0001f);
    controller.m[0][3]-=step.x;controller.m[1][3]-=step.y;
    assert(move.update(controller,102,screen));
    assert(std::abs(screen.x)<.0001f && std::abs(screen.y-1.4f)<.0001f && std::abs(screen.z+2)<.0001f);
  }
  // Decompose relative to the initial grab ray, including diagonal/sideways
  // grabs. A mixed gesture retains the existing 6x depth response at 1.5 m.
  {
    screens::ArrangeDrag move;screens::Layout screen;screen.x=.9f;screen.z=-1.2f;
    screens::Matrix controller;controller.m[1][3]=screen.y;
    const screens::Point hit{screen.x,screen.y,screen.z};assert(move.begin(controller,screen,100,&hit));
    controller.m[0][3]=.14f;controller.m[2][3]=-.02f;
    assert(move.update(controller,101,screen));
    assert(std::abs(screen.x-1.58f)<.0001f && std::abs(screen.z+1.44f)<.0001f);
  }
  // Range limits must not accumulate an invisible overshoot that makes the
  // first reverse gesture unresponsive.
  {
    screens::ArrangeDrag move;screens::Layout screen;screen.z=-2;
    screens::Matrix controller;controller.m[1][3]=screen.y;
    const screens::Point hit{screen.x,screen.y,screen.z};assert(move.begin(controller,screen,100,&hit));
    controller.m[0][3]=3;controller.m[1][3]=3;
    assert(move.update(controller,101,screen));assert(screen.x==10 && screen.y==5);
    controller.m[0][3]-=.01f;controller.m[1][3]-=.01f;
    assert(move.update(controller,102,screen));
    assert(std::abs(screen.x-9.95f)<.0001f && std::abs(screen.y-4.95f)<.0001f);
  }
  screens::SizeSnap snap;snap.targets({2});
  assert(std::abs(snap.apply(1.97f)-2)<0.0001f);
  assert(snap.apply(2.08f)==2); // held inside the wider release threshold
  assert(snap.apply(2.12f)>2.1f); // pull through; no permanent constraint
  assert(snap.apply(1.99f)==2); // approaching again can reacquire
  snap.targets({});assert(snap.apply(2.01f)>2); // hidden/removed neighbor releases
  screens::Layout a,b;b.x=2.1f;
  assert(screens::adjacent(a,0.5625f,b,0.75f));
  b.x=8;assert(!screens::adjacent(a,0.5625f,b,0.75f));
  b.x=2;b.z=-4;assert(!screens::adjacent(a,0.5625f,b,0.75f));
  b.z=a.z;b.yaw=180;assert(!screens::adjacent(a,0.5625f,b,0.75f));
  screens::ArrangeDrag drag;
  screens::Layout layout;
  screens::Matrix hand; hand.m[1][3] = layout.y;
  assert(drag.begin(hand, layout, 2000));
  hand.m[0][3] = 0.5f;
  assert(drag.update(hand, 2010, layout));
  assert(std::abs(layout.x-2.0f) < 0.0001f && std::abs(layout.y-1.4f) < 0.0001f);
  screens::Matrix turned{{{0,0,1,1}, {0,1,0,1.4f}, {-1,0,0,0}}};
  assert(drag.update(turned, 2020, layout));
  assert(std::abs(layout.x-4.0f)<0.0001f && std::abs(layout.z+1.5f)<0.0001f && std::abs(layout.yaw)<0.001f);
  drag.end();
  assert(!drag.update(hand, 2030, layout));
  assert(drag.begin(hand, layout, 3000));
  hand.m[0][3] = 100;
  assert(drag.update(hand, 3010, layout));
  assert(layout.x == 10);
  assert(!drag.update(hand, 34001, layout)); // A lost release has a bounded lifetime.
  assert(!drag.active());
  screens::Matrix bad; bad.m[0][0] = std::numeric_limits<float>::quiet_NaN();
  assert(!drag.begin(bad, layout, 0));
  assert(drag.begin(screens::Matrix{}, layout, 1));
  assert(!drag.update(bad, 2, layout) && !drag.active());
  layout.width = 2;
  assert(screens::resize(layout, 1) && layout.width>2);
  for (int i=0; i<100; ++i) screens::resize(layout, 10);
  assert(layout.width == 8);
  for (int i=0; i<100; ++i) screens::resize(layout, -10);
  assert(layout.width == 0.3f);
  assert(!screens::resize(layout, std::numeric_limits<float>::infinity()));
  layout=screens::Layout{};hand=screens::Matrix{};
  assert(drag.begin(hand,layout,40000));
  drag.adjust(1,1,0.5f);assert(drag.update(hand,40010,layout));
  assert(layout.z < -3 && layout.yaw==0 && layout.x>0.7f);
  drag.adjust(-1,-1,0.5f);assert(drag.update(hand,40020,layout));assert(layout.z>=-0.31f && layout.yaw==0);
  screens::BendDrag bend;
  layout=screens::Layout{};assert(bend.begin(hand,layout,50000));
  hand.m[2][3]=0.3f;assert(bend.update(hand,50010,layout));assert(layout.curvature>0.2f);
  hand.m[2][3]=-0.3f;assert(bend.update(hand,50020,layout));assert(layout.curvature==0);
  hand.m[2][3]=3;assert(bend.update(hand,50030,layout));assert(layout.curvature==0.35f);
  assert(!bend.update(hand,80001,layout)&&!bend.active());
  // Crossing the ceiling and carrying sideways preserve the chosen orientation.
  layout={0,1.2f,-1.5f,25,2,0.1f,65,12};hand=screens::Matrix{};
  assert(drag.begin(hand,layout,90000));hand.m[0][3]=0.4f;hand.m[1][3]=0.3f;
  assert(drag.update(hand,90010,layout));assert(std::abs(layout.yaw-25)<0.001f && std::abs(layout.pitch-65)<0.001f && std::abs(layout.roll-12)<0.001f);
  // Grip rotation supports pitch, including a screen facing down from the ceiling.
  layout=screens::Layout{};hand=screens::Matrix{};assert(drag.begin(hand,layout,91000));
  screens::Layout tilt;tilt.pitch=90;auto ceiling=screens::frame(tilt);
  assert(drag.update(ceiling,91010,layout,true));assert(std::abs(layout.pitch-90)<0.001f);
  const auto held=screens::frame(layout);assert(held.m[1][2]<-0.999f);
  // Releasing Grip freezes orientation despite further wrist movement.
  assert(drag.update(hand,91020,layout,false));assert(std::abs(layout.pitch-90)<0.001f);
  screens::Layout turn;turn.yaw=20;auto yawed=screens::frame(turn);
  assert(drag.update(yawed,91030,layout,false));assert(std::abs(layout.pitch-90)<0.001f);
  assert(drag.update(hand,91040,layout,true)); // Grip measures the latest delta, never the entire nongrip interval
  // Head tracking and wrist motion cannot turn the screen during placement.
  layout={0,1.4f,-1.5f,25,2,0.1f,35,12};hand=screens::Matrix{};screens::Point wearer{0,1.4f,0};
  assert(drag.begin(hand,layout,92000,nullptr,&wearer));
  hand.m[0][3]=0.5f;hand.m[1][3]=0.4f;
  assert(drag.update(hand,92010,layout,false,&wearer));
  assert(layout.yaw==25 && layout.pitch==35 && layout.roll==12);
  screens::Layout wrist;wrist.yaw=20;wrist.pitch=15;auto bent=screens::frame(wrist);
  bent.m[0][3]=hand.m[0][3];bent.m[1][3]=hand.m[1][3];
  assert(drag.update(bent,92020,layout,false,&wearer));assert(layout.yaw==25 && layout.pitch==35 && layout.roll==12);
  assert(drag.update(hand,92030,layout,true,&wearer));assert(std::abs(layout.yaw-25)>1 || std::abs(layout.pitch-35)>1);
  // Physical push/pull retains 6x at normal reach; lateral placement now uses 4x.
  layout=screens::Layout{};hand=screens::Matrix{};hand.m[1][3]=layout.y;assert(drag.begin(hand,layout,93000));
  hand.m[2][3]=-0.1f;assert(drag.update(hand,93010,layout));assert(std::abs(layout.z+2.1f)<0.001f);
  hand.m[0][3]=0.2f;assert(drag.update(hand,93020,layout));assert(std::abs(layout.x-0.8f)<0.001f);
  drag.push(-0.4f);assert(drag.update(hand,93030,layout));assert(layout.z>-1.71f && layout.z<-1.69f);
  // Physical translation is independent of frame count and wrist aim. Holding
  // a ray at a different angle must not cancel a push or orbit the grabbed point.
  for(int steps:{1,10,60}){
    layout={0,1.4f,-2,25,2,0,30,15};hand=screens::Matrix{};hand.m[1][3]=1.4f;
    const screens::Point hit{0,1.4f,-2};assert(drag.begin(hand,layout,94000,&hit));
    for(int step=1;step<=steps;++step){const float t=float(step)/steps;screens::Layout rotation;rotation.yaw=65*t;rotation.pitch=25*t;
      hand=screens::frame(rotation);hand.m[0][3]=0.4f*t;hand.m[1][3]=1.4f+0.2f*t;hand.m[2][3]=-0.2f*t;
      assert(drag.update(hand,94000+step,layout,false));}
    assert(std::abs(layout.x-2.0f)<0.001f && std::abs(layout.y-2.4f)<0.001f && std::abs(layout.z+3.4f)<0.001f);
    assert(layout.yaw==25 && layout.pitch==30 && layout.roll==15);
  }
  // Bend direction follows the wearer even from the reverse side or overhead.
  layout=screens::Layout{};hand=screens::Matrix{};const screens::Point behind{0,0,-1};
  assert(bend.begin(hand,layout,100000,&behind));hand.m[2][3]=-0.05f;
  assert(bend.update(hand,100010,layout));assert(std::abs(layout.curvature-0.175f)<0.0001f);
  hand.m[2][3]=-1;assert(bend.update(hand,100020,layout));assert(layout.curvature==0.35f);
  hand.m[2][3]=-0.99f;assert(bend.update(hand,100030,layout));assert(layout.curvature<0.32f); // no saturation dead zone
  for(float curve:{0.0f,0.15f,0.35f})for(float yaw:{-40.0f,0.0f,60.0f})for(float pitch:{-90.0f,-35.0f,0.0f,75.0f,90.0f})for(float roll:{0.0f,40.0f})for(float u:{0.0f,0.25f,0.5f,0.75f,1.0f})for(float v:{0.0f,0.5f,1.0f}){
    layout={1,1.5f,-2,yaw,2,curve,pitch,roll};
    const auto basis=screens::frame(layout);assert(screens::valid(basis));
    screens::Layout decoded;screens::angles(basis,decoded);const auto restored=screens::frame(decoded);
    for(int r=0;r<3;++r)for(int c=0;c<3;++c)assert(std::abs(basis.m[r][c]-restored.m[r][c])<0.0005f);
    const float theta=2*float(M_PI)*curve*(u-0.5f),radius=curve?layout.width/(2*float(M_PI)*curve):0;
    const float x=curve?radius*std::sin(theta):(u-0.5f)*layout.width,z=curve?radius*(1-std::cos(theta)):0;
    const screens::Point hit=screens::apply(basis,{x,(v-0.5f)*layout.width*0.5625f,z});
    float actualU=0,actualV=0;assert(screens::surfaceUV(hit,layout,0.5625f,actualU,actualV));
    assert(std::abs(actualU-u)<0.0001f && std::abs(actualV-v)<0.0001f);
    // Resizing a tilted/rolled monitor keeps its opposite corner anchored.
    screens::ResizeDrag resize;screens::Matrix controller;const auto oldWidth=layout.width;
    const float factor=curve?std::sin(float(M_PI)*curve)/(float(M_PI)*curve):1;
    const float depth=curve?(1-std::cos(float(M_PI)*curve))/(2*float(M_PI)*curve):0;
    const auto anchor=screens::apply(basis,{-oldWidth*factor/2,oldWidth*0.5625f/2,oldWidth*depth});
    assert(resize.begin(controller,layout,0.5625f,curve,110000));
    const auto diagonal=screens::rotate(basis,{0.3f,-0.2f,0});
    controller.m[0][3]=diagonal.x;controller.m[1][3]=diagonal.y;controller.m[2][3]=diagonal.z;
    assert(resize.update(controller,110010,layout));assert(layout.width>oldWidth);
    const auto next=screens::apply(screens::frame(layout),{-layout.width*factor/2,layout.width*0.5625f/2,layout.width*depth});
    assert(std::abs(next.x-anchor.x)<0.0002f && std::abs(next.y-anchor.y)<0.0002f && std::abs(next.z-anchor.z)<0.0002f);
  }
  layout=screens::Layout{};layout.width=1.8f;hand=screens::Matrix{};
  screens::ResizeDrag matched;matched.targets({2});
  assert(matched.begin(hand,layout,0.5f,0,120000));
  hand.m[0][3]=0.19f;hand.m[1][3]=-0.095f;
  assert(matched.update(hand,120010,layout));assert(layout.width==2);
  assert(std::abs(layout.x-layout.width/2+0.9f)<0.0001f);
  hand.m[0][3]=0.35f;hand.m[1][3]=-0.175f;
  assert(matched.update(hand,120020,layout));assert(layout.width>2.1f);
  // Linked edges share a radius at unequal widths, arbitrary yaw/pitch/roll.
  for(float curve:{0.f,0.1f,0.3f})for(float tilt:{-80.f,0.f,75.f}){
    std::vector<screens::LinkedScreen> nodes{{"a",{0,2,-2,30,1.2f,curve,tilt,12}},{"b",{0,2,-2,0,1.8f}},{"c",{0,2,-2,0,0.8f}}};
    screens::Links links{{"a","b"},{"b","c"}};assert(screens::validLinks(links));
    assert(screens::reflow(nodes,links,"a"));
    for(int i=0;i<2;++i){const auto a=screens::edgePoint(nodes[i].layout,1),b=screens::edgePoint(nodes[i+1].layout,-1);
      assert(std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z)<0.0002f);
      assert(std::abs(nodes[i].layout.curvature/nodes[i].layout.width-nodes[i+1].layout.curvature/nodes[i+1].layout.width)<0.0001f);}
    assert(!screens::validLinks({{"a","b"},{"b","a"}}));
    assert(!screens::validLinks({{"a","b"},{"a","c"}}));
  }
  std::vector<screens::LinkedScreen> near{{"a",{0,1.4f,-1.5f,0,2}},{"b",{2.1f,1.4f,-1.5f,0,2}}};
  assert(screens::nearest(near,{},"a").target==1);
  near[1].layout.x=3;assert(screens::nearest(near,{},"a").target<0);
  // Edge snapping aligns once, without enabling linking or coupled movement.
  near[1].layout.x=2.1f;const screens::Links independent;
  assert(screens::snapEdges(near,independent,"a"));assert(independent.empty());
  assert(std::abs(near[0].layout.x-0.1f)<0.0001f);
  near[0].layout.x-=0.2f;assert(near[1].layout.x==2.1f);
  // One stable header for the group: between even groups; on the central
  // monitor for odd groups. Curved placement follows the common cylinder.
  for(float curve:{0.f,0.15f,0.35f}){
    std::vector<screens::LinkedScreen> nodes{{"a",{0,2,-2,20,1.2f,curve,30,10}},{"b",{0,2,-2,0,0.8f}}};
    screens::Links links{{"a","b"}};assert(screens::reflow(nodes,links,"a"));
    const auto header=screens::groupHeader(nodes,links,"b");assert(header.owner=="a");
    const auto aBasis=screens::frame(nodes[0].layout);const auto local=screens::inverseRotate(aBasis,{header.layout.x-nodes[0].layout.x,header.layout.y-nodes[0].layout.y,header.layout.z-nodes[0].layout.z});
    const float radius=nodes[0].layout.curvature?nodes[0].layout.width/(2*float(M_PI)*nodes[0].layout.curvature):0;
    assert(std::abs(local.x-(radius?radius*std::sin(0.4f/radius):0.4f))<0.0002f);
    nodes.push_back({"c",{0,2,-2,0,1.5f}});links.push_back({"b","c"});assert(screens::reflow(nodes,links,"a"));
    const auto odd=screens::groupHeader(nodes,links,"a");assert(odd.owner=="b");
    assert(std::abs(odd.layout.x-nodes[1].layout.x)<0.0001f && std::abs(odd.layout.z-nodes[1].layout.z)<0.0001f);
  }
  // Vertical seams are explicit, bidirectional, and bend inward as hinges.
  for(float hinge:{0.f,15.f,45.f}){
    std::vector<screens::LinkedScreen> rows{{"bottom",{0,1,-2,0,1.6f}},{"top",{0,2,-2,0,1.6f}}};
    screens::Links links{{"bottom","top",2,hinge}};assert(screens::validLinks(links));
    assert(screens::neighbor(links,"bottom",2)=="top" && screens::neighbor(links,"bottom",1).empty());
    assert(screens::reflow(rows,links,"bottom"));
    const auto seamA=screens::apply(screens::frame(rows[0].layout),{0,rows[0].layout.width*rows[0].aspect/2,0});
    const auto seamB=screens::apply(screens::frame(rows[1].layout),{0,-rows[1].layout.width*rows[1].aspect/2,0});
    assert(std::hypot(std::hypot(seamA.x-seamB.x,seamA.y-seamB.y),seamA.z-seamB.z)<0.0002f);
    assert(std::abs(rows[1].layout.pitch-hinge)<0.0002f);
    const auto before=rows;assert(screens::reflow(rows,links,"top"));
    assert(std::abs(rows[0].layout.z-before[0].layout.z)<0.0002f);
    assert(screens::groupHeader(rows,links,"bottom").owner=="top");
  }
  // Dome adjustment keeps the stack's middle fixed and brings BOTH outer
  // edges toward the viewer; selecting a different row cannot change the pivot.
  for(const std::string selected:{"lower","upper"}){
    std::vector<screens::LinkedScreen> rows{{"lower",{0,1.2f,-2,0,1.6f}},{"upper",{0,2.1f,-2,0,1.6f}}};
    screens::Links straight{{"lower","upper",2,0}};screens::Matrix middle;
    assert(screens::reflow(rows,straight,selected,nullptr,&middle));
    screens::Links dome{{"lower","upper",2,60}};assert(screens::reflow(rows,dome,selected,&middle));
    assert(std::abs(rows[0].layout.pitch+30)<0.001f && std::abs(rows[1].layout.pitch-30)<0.001f);
    const auto lowerOuter=screens::apply(screens::frame(rows[0].layout),{0,-0.45f,0});
    const auto upperOuter=screens::apply(screens::frame(rows[1].layout),{0,0.45f,0});
    const auto seamA=screens::apply(screens::frame(rows[0].layout),{0,0.45f,0}),seamB=screens::apply(screens::frame(rows[1].layout),{0,-0.45f,0});
    assert(std::abs(seamA.z-seamB.z)<0.0001f && std::abs(seamA.y-seamB.y)<0.0001f);
    assert(lowerOuter.z>seamA.z+0.4f && upperOuter.z>seamA.z+0.4f);
    screens::Matrix after;assert(screens::reflow(rows,dome,selected,nullptr,&after));
    for(int r=0;r<3;++r)for(int c=0;c<4;++c)assert(std::abs(after.m[r][c]-middle.m[r][c])<0.0001f);
  }
  std::vector<screens::LinkedScreen> stackedNear{{"lower",{0,1,-2,0,1.6f}},{"upper",{0,1.95f,-2,0,1.6f}}};
  const auto above=screens::nearest(stackedNear,{},"lower");assert(above.target==1 && above.side==2);
  assert(screens::snapEdges(stackedNear,{},"upper"));
  std::cout << "Independent move/rotate, ceiling tilt, curved hit mapping, anchored resizing and responsive bending passed\n";
}
