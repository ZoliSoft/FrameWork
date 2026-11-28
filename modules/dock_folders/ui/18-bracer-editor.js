  // The layout: the Bracer unrolled, one row per rail named for where it faces, Top first. Its
  // columns run along the arm as you see it held in front of you: on the left arm the wrist end
  // is on the right, on the right arm on the left. Choose a button, then an empty slot to move it
  // there (or another button to swap with); or drag it. Works the same by touch, laser or mouse.
  function renderCuffEditor(native,wrist) {
    const keys=cuffKeys(wrist),slots=cuffSlots(wrist),rails=cuffRails(wrist),right=wrist.hand==='right';
    if(!keys.includes(bracerEditButton))bracerEditButton=keys[0]||'';
    const occupant={};for(const key of keys){const spot=cuffSpot(wrist,key);occupant[spot.face+':'+cuffSlotOf(wrist,spot)]=key;}
    const columns=Array.from({length:slots},(_,i)=>right?i:slots-1-i);
    const board=node('div',null,'fw-cuff-map');board.setAttribute('role','group');board.setAttribute('aria-label','Bracer layout');
    board.style.gridTemplateColumns=`minmax(96px,auto) repeat(${slots},minmax(30px,1fr))`;
    board.appendChild(node('span'));
    board.appendChild(append(node('span',null,'fw-cuff-ends'),node('span',right?'◂ Wrist':'◂ Elbow'),node('span',right?'Elbow ▸':'Wrist ▸')));
    const cells=[];let dragEnd=0;
    const pick=(face,slot)=>{
      if(Date.now()-dragEnd<400)return;
      const key=occupant[face+':'+slot];
      if(key&&key!==bracerEditButton){bracerEditButton=key;render();return;}
      if(!key&&bracerEditButton)cuffMove(native,wrist,bracerEditButton,face,slot);
    };
    for(let order=0;order<8;order++){
      const rail=rails.find(r=>r.order===order);
      const name=append(node('span',null,'fw-cuff-rail'),railGlyph(order,wrist.hand),
        append(node('span'),...[node('span',rail.name,'fw-cuff-rail-name'),rail.hint&&node('span',rail.hint,'fw-cuff-rail-hint')].filter(Boolean)));
      board.appendChild(name);
      for(const slot of columns){
        const key=occupant[rail.face+':'+slot],where=`${rail.name} rail, slot ${slot+1} from the wrist`;
        const cell=action(null,()=>pick(rail.face,slot),'fw-cuff-cell'+(key?' fw-filled':'')+(key&&key===bracerEditButton?' fw-selected':''));
        cell.dataset.face=String(rail.face);cell.dataset.slot=String(slot);
        if(key){cell.appendChild(buttonArt(wrist,key));cell.title=cuffLabel(key);
          cell.setAttribute('aria-label',`${cuffLabel(key)}: ${where}`);cell.setAttribute('aria-pressed',String(key===bracerEditButton));}
        else cell.setAttribute('aria-label',`Empty: ${where}`);
        cells.push(cell);board.appendChild(cell);
      }
    }
    const notice=node('p',null,'fw-muted fw-cuff-notice');notice.setAttribute('aria-live','polite');
    const selected=bracerEditButton?cuffSpot(wrist,bracerEditButton):null;
    notice.textContent=!keys.length?'Add buttons below.':`${cuffLabel(bracerEditButton)} is selected (${cuffWhere(wrist,selected,rails)}). `+
      'Choose a slot to move it, or drag it onto a button to swap.';
    // Dragging: the slot under the pointer is marked green (fits), blue (swap) or red (no room).
    let drag=null;
    const target=event=>cells.find(cell=>{const r=cell.getBoundingClientRect?.();
      return r&&event.clientX>=r.left&&event.clientX<r.left+r.width&&event.clientY>=r.top&&event.clientY<r.top+r.height;});
    const mark=cell=>{for(const other of cells)other.classList.remove('fw-drop','fw-swap','fw-blocked');
      if(!cell||!drag)return null;
      const plan=cuffPlan(wrist,drag.key,Number(cell.dataset.face),Number(cell.dataset.slot));
      cell.classList.add(plan.error?'fw-blocked':plan.swap?'fw-swap':'fw-drop');return plan;};
    board.dataset.fwTouchDrag='';
    board.addEventListener('pointerdown',event=>{
      const cell=event.target?.closest?.('.fw-cuff-cell')||cells.find(c=>c===event.target);
      const key=cell&&occupant[cell.dataset.face+':'+cell.dataset.slot];
      if(!key||event.button!==0)return;
      drag={key,id:event.pointerId,x:event.clientX,y:event.clientY,moved:false,cell:null};
    });
    board.addEventListener('pointermove',event=>{
      if(!drag||event.pointerId!==drag.id)return;
      if(!drag.moved){if(Math.hypot(event.clientX-drag.x,event.clientY-drag.y)<6)return;
        drag.moved=true;holdRender();board.setPointerCapture?.(drag.id);board.classList.add('fw-dragging');}
      drag.cell=target(event);const plan=mark(drag.cell);
      notice.textContent=!drag.cell?'Release outside the rails to cancel.':`${cuffLabel(drag.key)} → ${drag.cell.getAttribute('aria-label').replace(/^[^:]*: /,'')}: `+
        (plan.error||(plan.swap?'release to swap with '+cuffLabel(plan.swap):'release to place'));
    });
    const finish=(event,cancel)=>{
      if(!drag||(event.pointerId!=null&&event.pointerId!==drag.id))return;
      const done=drag;drag=null;mark(null);board.classList.remove('fw-dragging');
      if(!done.moved)return;
      dragEnd=Date.now();board.releasePointerCapture?.(done.id);
      const cell=cancel?null:target(event)||done.cell;
      if(cell){bracerEditButton=done.key;cuffMove(native,wrist,done.key,Number(cell.dataset.face),Number(cell.dataset.slot));}
      releaseRender();
    };
    board.addEventListener('pointerup',event=>finish(event,false));
    board.addEventListener('pointercancel',event=>finish(event,true));
    board.addEventListener('lostpointercapture',event=>finish(event,true));
    block(board);block(notice);
    if(!bracerEditButton)return;
    const key=bracerEditButton;
    setting('Selected: '+cuffLabel(key),key==='framework'?null:action('Remove',()=>cuffRemove(native,wrist,key),'fw-danger'),
      key==='framework'?'Hide it with FrameWork Button above; the other buttons then stay out.':'Removing puts it back under Add Buttons.');
    setting('Selected Button Rotation',slideControl('Selected Button Rotation',-180,180,15,wrist.buttonRotations?.[key]||0,
      value=>Math.round(value)+'°',value=>native.wrist({buttonRotations:{...(wrist.buttonRotations||{}),[key]:value}})),
      'Turns only this button’s artwork.',{stack:true});
  }
  // Modules and quick actions not on this Bracer yet: one press puts each in the first free slot.
  function renderCuffTray(native,wrist){
    const rail=wrist.rail||[],missing=Object.keys(BRACER_NAMES).filter(id=>!rail.includes(id));
    if(!missing.length){block(node('p','Everything is on this Bracer.','fw-muted'));return;}
    for(const [title,quick] of [['Modules',false],['Quick Actions',true]]){
      const ids=missing.filter(id=>!!BRACER_QUICK[id]===quick);if(!ids.length)continue;
      const chips=ids.map(id=>{
        const chip=action(null,()=>{
          const spot=cuffFirstFree(wrist,id);
          if(!spot){setError('There is no free slot. Make the Bracer longer, the buttons smaller, or remove a button.');return;}
          bracerEditButton=id;cuffMove(native,wrist,id,spot.face,spot.slot);
        },'fw-cuff-chip');
        append(chip,glyph(WRIST_GLYPHS[id]||'settings'),node('span',BRACER_NAMES[id]));
        chip.setAttribute('aria-label','Add '+BRACER_NAMES[id]);if(BRACER_QUICK[id])chip.title=BRACER_QUICK[id];
        return chip;
      });
      setting(title,null,quick?'Direct controls that act when pressed (hover for details).':'');
      block(append(node('div',null,'fw-cuff-tray'),...chips));
    }
  }
  // The PC's 3D preview: the Bracer to scale, turned with the mouse. Every button shows: those on
  // the far side faintly, and the arm's buttons faintly while the Bracer is retracted. Each rail's
  // name is written at its elbow end. Pressing a button uses it as in the headset; dragging one
  // onto a slot moves it there (onto another button swaps the two).
  function renderCuffStage(wrist,native) {
    // Its view controls at the top, centred; the model under them, as tall as it can turn to be.
    if(!bracerStage){bracerStage=append(node('section',null,'fw-group fw-bracer-box'),
      node('div',null,'fw-cuff-view'),node('div',null,'fw-bracer-stage fw-cuff-stage'));bracerStage.dataset.fwGroup='Preview';}
    const stage=bracerStage.children[1];stage._cuffWrist=wrist;stage._native=native;
    stage.setAttribute('aria-label','Rotate Bracer preview');stage.setAttribute('role','group');stage.tabIndex=0;
    stage.style.touchAction='none';stage.style.cursor=stage._orbitDrag?'grabbing':'grab';
    const orbit=bracerCameras[bracerSelection],{dot,mul,add,sub,unit,cross,turn}=cuffMath;
    const keys=cuffKeys(wrist),rails=cuffRails(wrist);
    const viewFace=bracerPreviewFace??(keys.includes('framework')?cuffSpot(wrist,'framework').face:0);
    const redraw=()=>{
      if(stage._orbitFrame)return;
      if(window.requestAnimationFrame)stage._orbitFrame=window.requestAnimationFrame(()=>{stage._orbitFrame=0;stage._paintCamera?.();});
      else stage._paintCamera?.();
    };
    if(!stage._orbitBound){
      stage._orbitBound=true;stage.dataset.fwTouchDrag='';const wrap=value=>((value+180)%360+360)%360-180;
      stage.addEventListener('pointerdown',event=>{
        if(![0,2].includes(event.button)||(event.button===0&&event.target?.closest?.('button,iframe,input,select')))return;
        event.preventDefault();event.stopPropagation();holdRender();
        stage._orbitDrag={id:event.pointerId,x:event.clientX,y:event.clientY,...bracerCameras[bracerSelection]};
        stage.setPointerCapture?.(event.pointerId);stage.style.cursor='grabbing';
      });
      stage.addEventListener('pointermove',event=>{
        const drag=stage._orbitDrag;if(!drag||drag.id!==event.pointerId)return;
        const camera=bracerCameras[bracerSelection],dx=event.clientX-drag.x,dy=event.clientY-drag.y;
        if(event.shiftKey)camera.roll=wrap(drag.roll+dx*.6);
        else{camera.yaw=wrap(drag.yaw+dx*.6);camera.pitch=wrap(drag.pitch+dy*.6);}
        redraw();
      });
      const finish=event=>{
        const drag=stage._orbitDrag;if(!drag||(event.pointerId!=null&&drag.id!==event.pointerId))return;
        stage._orbitDrag=null;stage.releasePointerCapture?.(drag.id);stage.style.cursor='grab';releaseRender();
      };
      for(const name of ['pointerup','pointercancel','lostpointercapture'])stage.addEventListener(name,finish);
      stage.addEventListener('contextmenu',event=>event.preventDefault());
      stage.addEventListener('keydown',event=>{
        const camera=bracerCameras[bracerSelection];
        if(event.key==='Home'){Object.assign(camera,{yaw:0,pitch:0,roll:0});camera.base=null;}
        else if(event.key==='ArrowLeft'||event.key==='ArrowRight'){
          const key=event.shiftKey?'roll':'yaw';camera[key]=wrap(camera[key]+(event.key==='ArrowLeft'?-6:6));
        }else if(event.key==='ArrowUp'||event.key==='ArrowDown')camera.pitch=wrap(camera.pitch+(event.key==='ArrowUp'?-6:6));
        else return;event.preventDefault();redraw();
      });
    }
    if(!bracerWindow){bracerFrame=makeBracerFrame();bracerScreen=append(node('div',null,'fw-bracer-screen'),bracerFrame);
      bracerWindow=append(node('div',null,'fw-bracer-window'),bracerScreen);stage.appendChild(bracerWindow);
      bracerShown='';bracerTarget=null;bracerArmShown=bracerArmOut=bracerOpen;}
    const old=new Set([bracerWindow,...bracerArm.values()]);for(const child of Array.from(stage.children))if(!old.has(child))child.remove();
    for(const child of Array.from(bracerStage.children).slice(2))child.remove();
    const width=Math.max(200,content.clientWidth-40),shape=cuffShape(wrist),basis=cuffBasis(wrist);
    const point=local=>cuffBodyPoint(local,wrist,basis),centre=point([0,shape.length*shape.scale/2,0]);
    const away=wrist.hand==='right'?1:-1;
    const resetCamera=face=>{
      bracerPreviewFace=face;Object.assign(orbit,{yaw:0,pitch:0,roll:0});orbit.base=null;renderCuffStage(wrist,native);
    };
    // The camera looks at the chosen rail from outside. It is aimed again whenever what it was
    // aimed from changes (the fit, the arm, the rail), keeping the user's turns: aimed once and
    // kept, a change left it looking from the old side, the buttons behind the shell.
    const baseFor=JSON.stringify([viewFace,away,basis.down,basis.circum,basis.face]);
    const getBase=()=>{
      if(!orbit.base||orbit.baseFor!==baseFor){const t=viewFace*Math.PI/4,radial=unit(add(mul(basis.circum,Math.sin(t)),mul(basis.face,Math.cos(t))));
        const x=mul(basis.down,away);orbit.base=[x,unit(cross(radial,x)),radial];orbit.baseFor=baseFor;}
      return orbit.base;
    };
    const radius=along=>(shape.radius+shape.flare*along/shape.length)/Math.cos(Math.PI/8);
    const k=Math.min((width-150)/(shape.length*shape.scale+.04),330/(2*Math.hypot(shape.length*.5,shape.radius+shape.flare)*shape.scale+.06),1600);
    // The model turns freely about its middle: it stays within this far of it (its rails' names just past it).
    const reach=Math.ceil((Math.hypot(shape.length*.5,shape.radius+shape.flare)*shape.scale+.012)*k+24);
    const panelW=(wrist.panelWidth||.22)*k,panelH=bracerModule?(wrist.panelHeight||.16)*k:0,top=panelH+(bracerModule?35:0),height=top+2*reach;
    stage.style.width=width+'px';stage.style.height=height+'px';stage.classList.toggle('fw-arm-out',bracerArmOut);
    const svg=svgNode('svg',{viewBox:`0 0 ${width} ${height}`,class:'fw-cuff-wire'});svg.style.height=height+'px';stage.insertBefore(svg,bracerWindow);
    const surfaces=[];
    for(let face=0;face<8;face++){
      const points=[];for(const [along,edge] of [[0,-.5],[shape.length,-.5],[shape.length,.5],[0,.5]]){
        const t=(face+edge)*Math.PI/4;points.push(point([Math.sin(t)*radius(along)*shape.scale,along*shape.scale,Math.cos(t)*radius(along)*shape.scale]));
      }
      const polygon=svgNode('polygon',{fill:'var(--fw-accent)','fill-opacity':Math.max(.015,Math.min(.35,wrist.shellOpacity??.045)),
        stroke:'var(--fw-accent)','stroke-opacity':.3,'stroke-width':1});svg.appendChild(polygon);
      // Its name, just past the elbow end.
      const label=svgNode('text',{'text-anchor':'middle','font-size':11,class:'fw-cuff-rail-label'});label.textContent=rails[face].name;
      const t=face*Math.PI/4,r=radius(shape.length),end=along=>point([Math.sin(t)*r*shape.scale,along*shape.scale,Math.cos(t)*r*shape.scale]);
      surfaces.push({face,polygon,points,label,labelAt:end(shape.length+.012),labelFrom:end(shape.length),
        radial:unit(add(mul(basis.circum,Math.sin(t)),mul(basis.face,Math.cos(t)))),centre:point(cuffPoint({face,along:shape.length/2,across:0},wrist))});
    }
    const hand=svgNode('circle',{r:7,fill:'none',stroke:'var(--fw-inactive)','stroke-width':2});svg.appendChild(hand);
    const originLabel=svgNode('text',{fill:'var(--fw-inactive)','font-size':12,'text-anchor':'middle'});originLabel.textContent='Controller';svg.appendChild(originLabel);
    for(const surface of surfaces)svg.appendChild(surface.label);
    const buttons=[],visible=new Set();
    for(const key of keys){
      visible.add(key);
      let button=bracerArm.get(key);
      if(!button){
        button=action(null,()=>{
          if(Date.now()-(button._movedAt||0)<400)return;
          if(key==='framework')bracerPress({open:!bracerOpen});
          else if(bracerOpen)bracerPress({page:bracerModule===key?'':key});
        },'fw-bracer-arm');
        bindCuffDrag(stage,button,key);bracerArm.set(key,button);stage.appendChild(button);
      }
      const retracted=key!=='framework'&&!bracerOpen;
      button.className='fw-bracer-arm'+((key==='framework'?bracerOpen:bracerModule===key)?' fw-active':'')+(retracted?' fw-retracted':'');
      const artwork=key==='framework'&&frameworkIconTree?'framework:icon':key;   // drawn again once the icon arrives
      if(button.dataset.fwArtwork!==artwork){button.replaceChildren(key==='framework'?frameworkGlyph():glyph(WRIST_GLYPHS[key]||'settings'));button.dataset.fwArtwork=artwork;}
      button.setAttribute('aria-label',key==='framework'?'FrameWork button: '+(bracerOpen?'retract the Bracer':'open the Bracer'):BRACER_NAMES[key]||key);
      button.setAttribute('aria-pressed',String(key==='framework'?bracerOpen:bracerModule===key));
      button.title=cuffLabel(key)+' · '+cuffWhere(wrist,cuffSpot(wrist,key),rails)+(retracted?' (retracted: press the FrameWork button)':'');
      const frame=cuffButtonFrame(cuffSpot(wrist,key),wrist,key,basis);
      if(key!=='framework')frame.origin=add(frame.origin,mul(frame.face,.002*shape.scale));
      const size=cuffSize(wrist,key)*shape.scale*k;
      button.style.width=size+'px';button.style.height=size+'px';
      buttons.push({key,button,frame,size,retracted,enabled:key==='framework'||WRIST_ENABLED[key]?.()!==false});
    }
    for(const [key,button] of bracerArm)if(!visible.has(key)){button.remove();bracerArm.delete(key);}
    let handle=null;
    if(wrist.locked===false){
      const frame=cuffButtonFrame({face:cuffHandleFace(wrist),along:(wrist.handleAlong??.5)*shape.length,across:0},wrist,'',basis);
      const at=add(frame.origin,mul(frame.face,(wrist.handleOffset??.025)*shape.scale));
      const circle=svgNode('circle',{r:10,fill:'var(--fw-surface)',stroke:'var(--fw-accent-blue)','stroke-width':2}),
        label=svgNode('text',{'text-anchor':'middle',fill:'var(--fw-text)','font-size':12});label.textContent='Move handle';svg.appendChild(circle);svg.appendChild(label);handle={at,circle,label};
    }
    stage._paintCamera=()=>{
      let [x,y,z]=getBase();[x,z]=turn(x,z,20+orbit.yaw);[y,z]=turn(y,z,orbit.pitch);[x,y]=turn(x,y,orbit.roll);
      const project=world=>{const local=sub(world,centre);return [width/2+dot(local,x)*k,top+reach-dot(local,y)*k];};
      stage._project=project;stage._view=z;
      for(const surface of [...surfaces].sort((a,b)=>dot(sub(a.centre,b.centre),z))){
        surface.polygon.setAttribute('points',surface.points.map(p=>project(p).join(',')).join(' '));
        surface.polygon.setAttribute('stroke-opacity',surface.face===viewFace?'.8':'.3');
        svg.insertBefore(surface.polygon,hand);
        const facing=dot(surface.radial,z),at=project(surface.labelAt),from=project(surface.labelFrom);
        surface.label.setAttribute('x',at[0]);surface.label.setAttribute('y',at[1]+4);
        surface.label.setAttribute('text-anchor',Math.abs(at[0]-from[0])<2?'middle':at[0]<from[0]?'end':'start');
        surface.label.setAttribute('opacity',facing>-.15?String(Math.min(1,.35+facing)):'0');
        surface.label.setAttribute('fill',surface.face===viewFace?'var(--fw-accent)':'var(--fw-inactive)');
      }
      // The controller (it can stand past the model): kept at the stage's edge then.
      const handAt=project([0,0,0]);hand.setAttribute('cx',Math.max(8,Math.min(width-8,handAt[0])));hand.setAttribute('cy',Math.max(top+8,Math.min(height-8,handAt[1])));
      originLabel.setAttribute('x',Math.max(40,Math.min(width-40,handAt[0])));originLabel.setAttribute('y',Math.max(top+18,Math.min(height-8,handAt[1]+24)));
      for(const {key,button,frame,size,enabled,retracted} of buttons){
        const facing=dot(frame.face,z)>=Math.cos(Math.min(85,(wrist.angle??45)+(key==='framework'?0:10))*Math.PI/180);
        const front=dot(frame.face,z)>0;
        // The far side stays visible, faintly, so the whole layout can be seen from any angle.
        button.style.display='';button.style.opacity=!front?'.22':retracted||!facing?'.5':'';
        button.style.pointerEvents=facing&&enabled?'auto':'none';button.disabled=!enabled||!facing;
        button.dataset.fwFacing=String(facing);button.dataset.fwFace=String(cuffSpot(wrist,key).face);
        if(stage._moving?.button===button)continue;
        const at=project(frame.origin);button.style.left=(at[0]-size/2)+'px';button.style.top=(at[1]-size/2)+'px';
        button.style.transform=`matrix(${dot(frame.across,x)},${-dot(frame.across,y)},${-dot(frame.up,x)},${dot(frame.up,y)},0,0)`;
        button.style.zIndex=String(100+Math.round(dot(sub(frame.origin,centre),z)*100));
      }
      if(handle){const at=project(handle.at);handle.circle.setAttribute('cx',at[0]);handle.circle.setAttribute('cy',at[1]);handle.label.setAttribute('x',at[0]);handle.label.setAttribute('y',at[1]-17);}
    };
    stage._paintCamera();
    bracerWindow.style.display=bracerModule?'block':'none';bracerWindow.style.left=Math.max(0,(width-panelW)/2)+'px';bracerWindow.style.top='0px';
    bracerWindow.style.width=Math.min(width,panelW)+'px';bracerWindow.style.height=panelH+'px';
    const zoom=wrist.panelZoom||1,cssW=(wrist.panelWidth||.22)*3125/zoom,cssH=(wrist.panelHeight||.16)*3125/zoom;
    bracerFrame.style.width=Math.round(cssW)+'px';bracerFrame.style.height=Math.round(cssH)+'px';bracerFrame.style.transform=`scale(${Math.min(width,panelW)/cssW})`;
    bracerAnim=wrist.anim??220;bracerRetractAfter=wrist.retractAfter||0;stage.style.setProperty('--fw-bracer-anim',bracerAnim+'ms');bracerSync();
    // Turning to face each rail in turn, by name.
    const step=by=>{const order=(rails[viewFace].order+by+8)%8;resetCamera(rails.find(r=>r.order===order).face);};
    const previous=action('‹',()=>step(-1)),next=action('›',()=>step(1));
    previous.setAttribute('aria-label','Turn to the previous rail');next.setAttribute('aria-label','Turn to the next rail');
    const facing=node('span',`Facing: ${rails[viewFace].name} rail`,'fw-cuff-facing');facing.setAttribute('aria-live','polite');
    bracerStage.children[0].replaceChildren(previous,facing,next,action('Reset View',()=>resetCamera(null),'fw-cuff-reset'));
    const notice=node('p','Drag the model to turn it; Shift-drag rolls it. Drag a button to another slot to move it, or onto another button to swap them. Press a button to use it as in the headset.','fw-muted');
    notice.setAttribute('aria-live','polite');stage._notice=notice;bracerStage.appendChild(notice);
  }
  // Moving a button in the 3D preview: once the pointer has moved a little, the slots on the near
  // side are marked and the nearest one under the pointer is chosen; releasing moves the button
  // there through the same rules as the layout. A press without moving stays a press.
  function bindCuffDrag(stage,button,key){
    let drag=null;
    const slotsInView=()=>{
      const wrist=stage._cuffWrist,basis=cuffBasis(wrist),z=stage._view,list=[];
      for(let face=0;face<8;face++)for(let slot=0;slot<cuffSlots(wrist);slot++){
        const frame=cuffButtonFrame({face,along:cuffAlong(wrist,slot),across:0},wrist,key,basis);
        if(cuffMath.dot(frame.face,z)<.15)continue;
        const [x,y]=stage._project(frame.origin),plan=cuffPlan(wrist,key,face,slot);
        const dot=svgNode('circle',{cx:x,cy:y,r:7,class:'fw-cuff-target'+(plan.error?' fw-blocked':plan.swap?' fw-swap':'')});
        stage.querySelector?.('.fw-cuff-wire')?.appendChild(dot);list.push({face,slot,x,y,plan,dot});
      }
      return list;
    };
    button.addEventListener('pointerdown',event=>{
      if(event.button!==0||!stage._native||!stage._project)return;
      event.stopPropagation();drag={id:event.pointerId,x:event.clientX,y:event.clientY,moved:false,targets:[],choice:null};
      button.setPointerCapture?.(event.pointerId);
    });
    button.addEventListener('pointermove',event=>{
      if(!drag||event.pointerId!==drag.id)return;
      if(!drag.moved){if(Math.hypot(event.clientX-drag.x,event.clientY-drag.y)<6)return;
        drag.moved=true;holdRender();stage._moving={button};drag.targets=slotsInView();
        drag.left=parseFloat(button.style.left)||0;drag.top=parseFloat(button.style.top)||0;button.classList.add('fw-moving');}
      const dx=event.clientX-drag.x,dy=event.clientY-drag.y;
      button.style.left=(drag.left+dx)+'px';button.style.top=(drag.top+dy)+'px';
      const half=(parseFloat(button.style.width)||0)/2,cx=drag.left+half+dx,cy=drag.top+half+dy;
      let best=null;for(const spot of drag.targets){const d=Math.hypot(spot.x-cx,spot.y-cy);if(d<36&&(!best||d<best.d))best={...spot,d};}
      for(const spot of drag.targets)spot.dot.classList?.toggle('fw-chosen',!!best&&spot.dot===best.dot);
      drag.choice=best;
      if(stage._notice)stage._notice.textContent=!best?'Move onto a slot on the near side, or release to cancel.':
        `${cuffLabel(key)} → ${RAIL_NAMES[cuffRails(stage._cuffWrist)[best.face].order]} rail, slot ${best.slot+1} from the wrist: `+
        (best.plan.error||(best.plan.swap?'release to swap with '+cuffLabel(best.plan.swap):'release to place'));
    });
    const finish=(event,cancel)=>{
      if(!drag||(event.pointerId!=null&&event.pointerId!==drag.id))return;
      const done=drag;drag=null;button.releasePointerCapture?.(done.id);
      if(!done.moved)return;
      button._movedAt=Date.now();stage._moving=null;button.classList.remove('fw-moving');
      for(const spot of done.targets)spot.dot.remove();
      if(!cancel&&done.choice&&!done.choice.plan.error)cuffMove(stage._native,stage._cuffWrist,key,done.choice.face,done.choice.slot);
      stage._paintCamera?.();releaseRender();
    };
    button.addEventListener('pointerup',event=>finish(event,false));
    button.addEventListener('pointercancel',event=>finish(event,true));
    button.addEventListener('lostpointercapture',event=>finish(event,true));
  }
  // A Bracer's settings, the same in the headset (Settings → Bracers) and on the PC (Frame
  // Controls → Bracer): which Bracer and whether it shows at the top, then three tabs. Buttons:
  // the layout, what is on it, sizes. Fit: the body and where it sits. Behavior: how it responds.
  function wristSettings(native) {
    const wrist = native.wristSettings;
    if(!wrist){if(!desktopPreview)group('Arms',bracerChooser);block(node('p','The secondary Bracer needs the updated Frame runtime. Quit SteamVR normally to load the update.','fw-muted'));return;}
    if(typeof wrist.bracerRadius!=='number'){
      if(!desktopPreview)group('Arms',bracerChooser);
      statusBanner('warn','Frame update ready','Quit SteamVR normally on the Frame to load the Bracer controls.');return;
    }
    if(typeof wrist.bracerFlare!=='number' || typeof wrist.buttonRotation!=='number' || typeof wrist.handleAlong!=='number' || !wrist.buttonSizingKnown)
      statusBanner('warn','Frame update ready','The newest Bracer controls load after a normal SteamVR restart on the Frame.');
    // Where each side of the wrist starts (left-hand values; the right hand is their mirror
    // image): the inner wrist, or the back of the wrist like a watch. Used by Reset and Default Location.
    const placeStart = {
      inner: {side:-0.035, lift:0.055, along:0.19, tilt:0, roll:65, spin:60},
      watch: {side:-0.08, lift:0.055, along:0.19, tilt:0, roll:-65, spin:60}};
    const menuStart = {railTurn:0, panelX:0, panelY:0.01, panelZ:0, panelTilt:0, panelTurn:0, panelRoll:0};
    const sizeStart = {size:0.045, angle:45, touch:0.015, railSize:0.045, railStep:0.04, panelWidth:0.22,
      panelHeight:0.16, panelZoom:1};
    const place = wrist.place === 'watch' ? 'watch' : 'inner';
    const defaults = {...sizeStart, ...placeStart[place], ...menuStart, anim:220};
    const placeKeys = [...Object.keys(placeStart.inner), ...Object.keys(menuStart)];
    const here = () => {
      const spot = {};
      for (const key of placeKeys) spot[key] = typeof wrist[key] === 'number' ? wrist[key] : defaults[key];
      return spot;
    };
    const stepper = (label, key, step, low, high, shown, hint = '') => {
      const value = typeof wrist[key] === 'number' ? wrist[key] : defaults[key];
      const set = next => native.wrist({[key]:Math.round(Math.max(low, Math.min(high, next)) * 10000) / 10000});
      setting(label, stepControl(label, shown(value), () => set(value - step), () => set(value + step),
        {canLess:value > low + 1e-6, canMore:value < high - 1e-6}), hint);
    };
    const slider = (label, key, low, high, step, fallback, format, hint = '', commit = null) => {
      const value = typeof wrist[key] === 'number' ? wrist[key] : fallback;
      setting(label, slideControl(label, low, high, step, value, format, commit || (next => native.wrist({[key]:next}))), hint, {stack:true});
    };
    const choice = (label, options, current, apply, hint = '') =>
      setting(label, segmented(label, options, current, apply), hint);
    const nearest = (options, value, fallback) => typeof value !== 'number' ? fallback :
      options.reduce((best, [option]) => Math.abs(option - value) < Math.abs(best - value) ? option : best, options[0][0]);
    const cm = value => (Math.round(value * 1000) / 10).toFixed(1) + ' cm';
    const degrees = value => Math.round(value) + '°';
    const percent = value => Math.round(value * 100) + '%';
    const inputs = [['touch', 'Touch'], ['laser', 'Laser'], ['both', 'Both']];
    // Sizes as the usual S/M/L frames, each standing for a size in metres.
    const metreSizes = (label, noun, values, current, key) => {
      const names = ['small', 'medium', 'large'];
      const index=typeof current==='number'?values.findIndex(value=>Math.abs(value-current)<1e-5):1;
      setting(label, sizeControl(noun, names[index], size => fitCuff(native,wrist,key,values[names.indexOf(size)]), 'fwWristSize'),
        `${cm(current??values[1])} across${index<0?' (a custom size)':''}.`, {group:label});
    };
    group('', () => {
      if(!desktopPreview)bracerChooser();
      switchSetting('Show This Bracer', wrist.on !== false, on => native.wrist({on}),
        {hint:'Off hides this Bracer and all of its buttons.'});
      if (wrist.on === false) return;
      choice('Arm', [['left', 'Left'], ['right', 'Right']], wrist.hand === 'right' ? 'right' : 'left', hand => native.wrist({hand}),
        'The other Bracer uses the other arm.');
      switchSetting('FrameWork Button',wrist.frameworkButton!==false,frameworkButton=>native.wrist({frameworkButton}),
        {hint:'The launcher that brings the other buttons out and puts them away. Off: they stay out.'});
      // Editing by hand: the lock (in the PC app, the one in the VR Preview's header).
      if(!desktopControls)setting('Edit Bracer',editLock(wrist.locked===false,'the Bracer',()=>native.wrist({locked:wrist.locked===false})),
        wrist.locked===false?'Unlocked: hold a button to move it, or the four-arrow handle to move the whole Bracer. Lock it when done.':
          'Unlock to arrange the Bracer by hand.');
    });
    if (wrist.on === false) return;
    const section=subnav('bracer-'+bracerSelection,'Bracer sections',[['buttons','Buttons'],['fit','Fit'],['behavior','Behavior']]);
    if(section==='buttons'){
      group('Layout',()=>renderCuffEditor(native,wrist),'Choose a button, then a slot');
      group('Add Buttons',()=>renderCuffTray(native,wrist));
      group('Size and Spacing',()=>{
        metreSizes('FrameWork Button Size','Framework button',[.035,.045,.06],wrist.size,'size');
        metreSizes('Other Button Size','module buttons',[.035,.045,.06],wrist.railSize,'railSize');
        slider('Slot Spacing','railStep',.025,.10,.005,.04,cm,'Distance between slots along a rail; never less than the buttons need.',
          value=>fitCuff(native,wrist,'railStep',value));
        slider('All Button Rotation','buttonRotation',-180,180,15,0,degrees,'Turns the artwork of every button on this Bracer.');
      });
    }else if(section==='fit'){
      // Easy setup: one Bracer placed as the other's mirror image on the other arm.
      const pair=panelControls(false),primary=pair?.wristSettings,secondary=pair?.secondaryWristSettings;
      if(primary&&secondary&&typeof pair.wrist==='function')group('Easy Setup',()=>{
        const onSecondary=bracerSelection==='secondary';
        setting(onSecondary?'Mirror the Primary Bracer':'Mirror onto the Secondary Bracer',
          action(onSecondary?'Mirror Primary':'Mirror to Secondary',()=>{
            const change=mirroredBracer(primary);
            if(onSecondary)native.wrist(change);else pair.wrist({...change,bracer:'secondary'});
          }),
          (onSecondary?'Places this Bracer':'Places the secondary Bracer')+' as the mirror image of the primary on the other arm: '+
          'where it sits, its body and its handle. Buttons and behavior stay as they are.');
      });
      group('Body',()=>{
        for(const [key,label,low,high,step,fallback,format,hint] of [
          ['bracerScale','Overall Scale',.5,2,.05,1,percent,'Scales the body, buttons and touch targets together.'],
          ['bracerLength','Length',.12,.6,.01,.36,cm,''],['bracerRadius','Wrist Radius',.03,.12,.005,.065,cm,''],
          ['bracerFlare','Elbow Flare',0,.10,.005,0,cm,'Widens the elbow end without changing the wrist end.'],
          ['shellOpacity','Body Opacity',0,.35,.01,.045,percent,'']])
          slider(label,key,low,high,step,fallback,format,hint,next=>fitCuff(native,wrist,key,next));
      });
      group('Position on the Arm',()=>{
        for(const [key,label,low,high,step,fallback,format] of [
          ['side','Across the Arm',-.3,.3,.005,-.035,cm],['lift','Away from the Controller',-.2,.3,.005,.055,cm],
          ['along','Along the Arm',-.15,.6,.005,.19,cm],['tilt','Tilt',-90,90,5,0,degrees],
          ['roll','Roll',-180,180,5,65,degrees],['spin','Turn',-180,180,5,60,degrees]])
          slider(label,key,low,high,step,fallback,format,'',next=>fitCuff(native,wrist,key,next));
        block(node('p','Or unlock the Bracer and move it by its four-arrow handle in the headset.','fw-muted'));
      });
      group('Movement Handle',()=>{
        // The page's own list (a native <select> cannot open inside the headset's panel).
        const rails=cuffRails(wrist),face=cuffHandleFace(wrist),automatic=!(Number.isInteger(wrist.handleFace)&&wrist.handleFace>=0);
        const railName=rail=>rail.name+(rail.order===5?' (default)':'');
        dropdownSetting('Handle Rail','Handle Rail: choose a rail',railName(rails[face]),handleRailOpen,
          ()=>{handleRailOpen=!handleRailOpen;render();},options=>{
            for(const rail of [...rails].sort((a,b)=>a.order-b.order)){
              const chosen=rail.face===face;
              const button=action(railName(rail),()=>{handleRailOpen=false;native.wrist({handleFace:rail.order===5?-1:rail.face});render();},
                chosen?'fw-on':'');
              button.setAttribute('role','option');button.setAttribute('aria-selected',String(chosen));
              options.appendChild(button);
            }
          });
        block(node('p',`The rail the handle stands on while the Bracer is unlocked${automatic?'; Bottom-inner follows the Bracer’s fit':''}. `+
          'It turns to face you wherever the arm is held.','fw-muted'));
        slider('Handle Along Arm','handleAlong',0,1,.05,.5,percent,'0% is the wrist end; 100% the elbow end.');
        slider('Handle Offset','handleOffset',0,.15,.005,.025,cm,'How far the handle stands out from its rail.');
        slider('Handle Rotation','handleRotation',-180,180,15,0,degrees,'Turns the handle, its Lock button and the guide together.');
        switchSetting('Show Editing Guide',wrist.handleGuide!==false,handleGuide=>native.wrist({handleGuide}));
        actions(action('Reset Handle',()=>native.wrist({handleFace:-1,handleAlong:.5,handleOffset:.025,handleRotation:0})));
      });
      group('Saved Position',()=>{
        // Each side's Default Location: where the user likes it, to come back to after a stray move.
        const homes = wrist.homes && typeof wrist.homes === 'object' ? wrist.homes : {};
        const home = homes[place];
        const atHome = !!home && placeKeys.every(key => typeof home[key] !== 'number' || Math.abs(home[key] - here()[key]) < 1e-4);
        setting('Default Location', null, !home ? 'Remember where the Bracer is now.' :
          atHome ? 'Everything is at its Default Location.' : 'Something has moved since it was set.');
        actions(action('Set Default Location', () => native.wrist({homes:{...homes, [place]:here()}}), '', atHome),
          action('Return to Default Location', () => native.wrist({...home}), 'fw-primary', !home || atHome),
          node('span', null, 'fw-spacer'),
          // Back to FrameWork's starting sizes and place; the arm, buttons, inputs, animation and
          // Default Locations stay.
          wristResetConfirm ? null : action('Reset Bracer', () => { wristResetConfirm = true; render(); }));
        if (wristResetConfirm) {
          const row = setting('Back to FrameWork’s starting sizes and position?', [
            action('Cancel', () => { wristResetConfirm = false; render(); }),
            action('Reset', () => {
              wristResetConfirm = false;
              native.wrist({...sizeStart, ...placeStart[place], ...menuStart,bracerRadius:.065,bracerLength:.36,bracerScale:1,bracerFlare:0,placements:{}});
              render();
            }, 'fw-danger')]);
          row.setAttribute('role', 'group'); row.setAttribute('aria-label', 'Reset Bracer?');
        }
      });
    }else{
      group('Buttons',()=>{
        choice('Button Input',inputs,['laser','both'].includes(wrist.buttonInput)?wrist.buttonInput:'touch',buttonInput=>native.wrist({buttonInput}),
          'Press with your other controller’s tip, its laser, or either.');
        stepper('Viewing Angle','angle',5,15,80,degrees,'How far a button can turn away from you and still show.');
        stepper('Touch Distance','touch',.005,.005,.06,cm,'How close the controller’s tip must come to press.');
        const speeds=[[0,'Off'],[380,'Slow'],[220,'Normal'],[120,'Fast']];
        choice('Animation',speeds,nearest(speeds,wrist.anim,220),anim=>native.wrist({anim}),'How quickly the buttons come out and go back.');
      });
      group('Putting Away',()=>{
        switchSetting('Retract When Out of View',wrist.retractAway===true,retractAway=>native.wrist({retractAway}),
          {hint:'Put the buttons away once you turn your wrist away.'});
        const delays=[[0,'Never'],[10,'10 s'],[30,'30 s'],[60,'1 min'],[300,'5 min']];
        choice('Retract After',delays,nearest(delays,wrist.retractAfter,0),retractAfter=>native.wrist({retractAfter}),
          'When no module is open and nothing has been pressed.');
      });
      group('Module Panel',()=>{
        choice('Panel Input', inputs, ['touch', 'laser'].includes(wrist.panelInput) ? wrist.panelInput : 'both',
          panelInput => native.wrist({panelInput}), 'Touch: tap to click, move to scroll, hold still to drag.');
        stepper('Width', 'panelWidth', 0.01, 0.10, 0.50, cm);
        stepper('Height', 'panelHeight', 0.01, 0.08, 0.40, cm);
        stepper('Text Size', 'panelZoom', 0.1, 0.5, 2.0, percent);
      });
      if(window.FrameWorkDesktop)group('On the PC',()=>{
        switchSetting('Mirror in the Headset',bracerMirror,on=>{bracerMirror=on;bracerLiveKey='';window.frameworkPreviewMirror?.(on);render();},
          {hint:'Presses on the preview act in the headset too, and the preview follows the headset.'});
        setting('Find It',action('Buzz',()=>bracerTest('buzz',{buzz:true}),'',!bracerLive()?.tracked),'Buzzes the controller this Bracer is on.');
      });
    }
  }
  // What makes up a Bracer's placement, copied to the other arm by Easy Setup. Positions are kept for
  // the left arm and mirrored by the overlay for the right, so the values copy as they are; a rail
  // `face` on one arm is rail 8 − face on the other.
  const BRACER_MIRROR_KEYS=['side','lift','along','tilt','roll','spin','railTurn','panelX','panelY','panelZ','panelTilt','panelTurn',
    'panelRoll','bracerRadius','bracerLength','bracerScale','bracerFlare','shellOpacity','handleAlong','handleOffset','handleRotation'];
  function mirroredBracer(from){
    const change={};
    for(const key of BRACER_MIRROR_KEYS)if(typeof from[key]==='number'&&Number.isFinite(from[key]))change[key]=from[key];
    if(['inner','watch'].includes(from.place))change.place=from.place;
    change.handleFace=Number.isInteger(from.handleFace)&&from.handleFace>=0&&from.handleFace<8?(8-from.handleFace)%8:-1;
    return change;
  }
  const BRACER_QUICK={bracer_lock:'Toggle editing and position locking. Unlock to move the Bracer using its handle.',
    bracer_home:'Restore the saved Default Location, keeping button sizes and body fit.',panel_toggle:'Show or hide the main FrameWork panel.'};
  const BRACER_NAMES = {accessibility:'Keyboard',home:'Apps', cooling:'Cooling', diagnostics:'Diagnostics', devices:'Devices', controls:'Controls', screens:'Monitors',
    customization:'Customization', tweaks:'Tweaks', manage:'Settings',bracer_lock:'Edit / Lock Bracer',bracer_home:'Reset Bracer',panel_toggle:'Toggle Panel'};
  const PANEL_MODULES=['home','cooling','diagnostics','devices','controls','screens','customization','tweaks'];
  function panelModuleOrder(){
    const saved=Array.isArray(dock().module_order)?dock().module_order:[];
    return [...new Set([...saved,...PANEL_MODULES])].filter(id=>PANEL_MODULES.includes(id));
  }
  function bindPanelModule(button,id){
    if(!button)return;button.dataset.fwPanelModule=id;
    button.classList.toggle('fw-module-unlocked',layoutUnlocked);
    const clear=()=>{for(const item of railElement?.children||[]){item.classList.remove('fw-module-before');item.classList.remove('fw-module-after');item.classList.remove('fw-module-dragging');}};
    const move=event=>{
      const drag=panelModuleDrag;if(!drag||drag.id!==event.pointerId||drag.button!==button)return;
      if(Math.hypot(event.clientX-drag.x,event.clientY-drag.y)<6&&!drag.moved)return;
      drag.moved=true;clear();button.classList.add('fw-module-dragging');
      const target=document.elementFromPoint?.(event.clientX,event.clientY)?.closest?.('[data-fw-panel-module]');
      drag.target=target?.dataset.fwPanelModule;drag.after=false;
      if(!drag.target||drag.target===id)return;
      const rect=target.getBoundingClientRect();drag.after=event.clientY>=rect.top+rect.height/2;
      target.classList.add(drag.after?'fw-module-after':'fw-module-before');
    };
    const finish=(event,cancel=false)=>{
      const drag=panelModuleDrag;if(!drag||drag.id!==event.pointerId||drag.button!==button)return;
      if(!cancel)move(event);
      panelModuleDrag=null;if(drag.moved)panelModuleClickAfter=Date.now()+400;
      clear();button.releasePointerCapture?.(drag.id);releaseRender();
      if(cancel||!drag.moved||!drag.target||drag.target===id)return;
      const order=panelModuleOrder().filter(key=>key!==id),at=order.indexOf(drag.target)+(drag.after?1:0);
      order.splice(at,0,id);request('set_module_order',{order});
    };
    button.addEventListener('pointerdown',event=>{
      if(!layoutUnlocked||event.button!==0)return;
      event.preventDefault();event.stopPropagation();holdRender();
      panelModuleDrag={button,id:event.pointerId,key:id,x:event.clientX,y:event.clientY,moved:false,target:null};
      button.setPointerCapture?.(event.pointerId);
    });
    button.addEventListener('pointermove',move);button.addEventListener('pointerup',event=>finish(event));
    button.addEventListener('pointercancel',event=>finish(event,true));button.addEventListener('lostpointercapture',event=>finish(event,true));
    button.addEventListener('keydown',event=>{
      if(!layoutUnlocked||!event.altKey||!['ArrowUp','ArrowDown'].includes(event.key))return;
      event.preventDefault();const order=panelModuleOrder(),at=order.indexOf(id),next=at+(event.key==='ArrowUp'?-1:1);
      if(next<0||next>=order.length)return;[order[at],order[next]]=[order[next],order[at]];request('set_module_order',{order});
    });
  }
