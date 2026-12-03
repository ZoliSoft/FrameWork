  async function refreshControls() {
    if (controlsLoading || !visible || !['controls','capture'].includes(page)) return;
    controlsLoading = true;
    const reply = await call('controls_status');
    controlsLoading = false;
    if (!visible || !['controls','capture'].includes(page)) return;
    controlsStatus = reply.ok ? reply.value : {error:reply.error || 'Controls unavailable'};
    if (replyChanged('controls', controlsStatus)) renderSoon();
  }
  async function controlsRequest(act, arg = {}) {
    const reply = await call(act, arg, 15000);
    if (!reply.ok) { setError(reply.error || 'Controls action failed'); return null; }
    error = ''; controlsStatus = reply.value; render();
    return reply.value;
  }
  function controlsChange(path, value) { return controlsRequest('set_controls', {changes:[[path, value]]}); }
  function controlsActionPicker(conf, live, section, slot, label) {
    const current = conf[section].actions[slot], key = section + ':' + slot, open = controlsOpen === key;
    const held = section === 'aux' && slot === 'long_press';
    const items = (live.catalog || []).filter(item => (!item.hold || held) && (!item.aux || section === 'aux'));
    const name = items.find(item => item.id === current)?.label || current.replace(/^command:/, '');
    dropdownSetting(label, label + ': choose what it does', name, open, () => { controlsOpen = open ? '' : key; render(); },
      options => {
        let heading = '';
        for (const item of items) {
          if (item.group !== heading) { heading = item.group; options.appendChild(node('div', heading, 'fw-section')); }
          const choice = action(item.label + (item.id === current ? ' · current' : ''), async () => {
            controlsOpen = '';
            if (item.id === current) render(); else await controlsChange([section, 'actions', slot], item.id);
          });
          choice.setAttribute('role', 'option'); choice.setAttribute('aria-selected', String(item.id === current));
          options.appendChild(choice);
        }
      });
    if (open && current !== 'none' && current !== 'passthrough_peek') actions(action('Try it now', async () => {
      const result = await controlsRequest('controls_run', {action:current});
      if (result) { controlsNotice = `${name}: ${result.result}`; render(); }
    }));
  }
  function renderControls() {
    const status = controlsStatus;
    if (!status?.settings) {
      // The keyboard does not need Controls' own service: its tab works without it.
      if (controlsTabs() === 'keyboard') { renderControlsKeyboard(); return; }
      block(node('p', status?.error || 'Reading Controls…', status?.error ? 'fw-error' : 'fw-muted')); return;
    }
    const conf = status.settings, live = status.status || {}, replaced = status.replaced || {};
    const auxApp = replaced.aux_shortcuts || {}, knockApp = replaced.knockthru || {};
    const others = [auxApp.running || auxApp.enabled ? 'Frame Aux Shortcuts' : '',
      knockApp.running || knockApp.registered ? 'KnockThru' : ''].filter(Boolean);
    const auxLive = live.aux || {};
    if (status.offline) statusBanner('off', 'Frame disconnected');
    else if (!live.available) statusBanner('off', 'Controls is not built on this Frame',
      'Reinstall FrameWork on the Frame: it builds Controls with the native panel.');
    else if (!live.running) statusBanner('off', 'Waiting for SteamVR', 'Controls starts with SteamVR.');
    else if (auxLive.conflict) statusBanner('warn', 'Frame Aux Shortcuts has the aux button',
      'Controls leaves the button alone while that app runs.');
    else if (auxLive.available === false && conf.aux.enabled) statusBanner('warn', 'The aux button is unavailable', auxLive.problem || '');
    else statusBanner('good', 'Controls is on', auxLive.head_pointer ? "No controllers: the aux button is SteamVR's head pointer for now." :
      live.scene_blocked ? `Knocks and taps are ignored in ${live.scene.name || 'this game'}.` : '');
    if (controlsNotice) content.appendChild(node('p', controlsNotice, 'fw-muted'));
    if (others.length) group('Replace the other apps', () => {
      setting(`${others.join(' and ')} ${others.length > 1 ? 'are' : 'is'} still running`, null,
        'Take over copies what they are set to do into Controls, then stops them and keeps them from starting. ' +
        'Nothing is deleted.');
      const armed = controlsConfirm === 'takeover';
      actions(action(armed ? 'Tap again to take over' : 'Take over', async () => {
        if (!armed) { controlsConfirm = 'takeover'; render(); setTimeout(() => { controlsConfirm = ''; render(); }, 5000); return; }
        controlsConfirm = '';
        const result = await controlsRequest('controls_takeover', {confirm:true});
        if (result) { controlsNotice = `Settings taken from ${result.imported.join(' and ') || 'neither app'}. ` +
          (result.done.join('. ') || 'Nothing needed stopping.'); render(); }
      }, armed ? 'fw-danger' : ''));
    });
    const tab = controlsTabs();
    if (tab === 'keyboard') { renderControlsKeyboard(); return; }
    if (tab === 'aux') {
      group('Aux button', () => {
        switchSetting('Use the aux button', conf.aux.enabled, on => controlsChange(['aux', 'enabled'], on),
          {hint:'Off: it does what SteamVR does with it.'});
        if (conf.aux.enabled) for (const [slot, label] of CONTROL_SLOTS.aux) controlsActionPicker(conf, live, 'aux', slot, label);
      });
      if (conf.aux.enabled) group('Timing', () => {
        setting('Hold for', stepControl('Hold time', `${(conf.aux.long_press_ms / 1000).toFixed(1)} s`,
          () => controlsChange(['aux', 'long_press_ms'], conf.aux.long_press_ms - 100),
          () => controlsChange(['aux', 'long_press_ms'], conf.aux.long_press_ms + 100),
          {canLess:conf.aux.long_press_ms > 300, canMore:conf.aux.long_press_ms < 3000}), 'How long a press counts as a hold.');
        setting('Between presses', stepControl('Press gap', `${conf.aux.gap_ms} ms`,
          () => controlsChange(['aux', 'gap_ms'], conf.aux.gap_ms - 50),
          () => controlsChange(['aux', 'gap_ms'], conf.aux.gap_ms + 50),
          {canLess:conf.aux.gap_ms > 150, canMore:conf.aux.gap_ms < 1000}),
          'How long to wait for another press. Longer is easier; shorter acts sooner.');
        switchSetting("SteamVR's select without controllers", conf.aux.head_pointer_original,
          on => controlsChange(['aux', 'head_pointer_original'], on),
          {hint:'With no controllers on, the button selects for the head pointer instead.'});
      });
    } else if (tab === 'knocks') renderControlsKnocks(conf, live);
    else renderControlsMore(conf, live, auxApp, knockApp);
    const events = live.events || [];
    if (events.length) group('Recent', () => {
      for (const item of events.slice(0, 6)) {
        const row = node('div', null, 'fw-event fw-event-' + (item.ok ? 'good' : 'bad'));
        append(row, node('span', new Date(item.at * 1000).toLocaleTimeString(), 'fw-event-time'),
          node('span', item.text + (item.detail ? ` · ${item.detail}` : ''), 'fw-event-text'));
        content.appendChild(row);
      }
    });
  }
  function controlsTabs() {
    return subnav('controls', 'Controls sections', [['aux', 'Aux button'], ['knocks', 'Knocks & taps'], ['keyboard', 'Keyboard'], ['more', 'Preferences']]);
  }
  // Controls → Keyboard. Use FrameWork Keyboard first: off, Steam's keyboard opens where Steam
  // puts it and nothing else here applies. On: its layouts, Keep Open, then each Bracer's Keyboard
  // button (Left, then Right): on that Bracer at its place (drawn below its sliders) or in the room,
  // and the place everything else's keyboard (Steam's menus, games) opens in the room. Move (in the
  // headset) carries a stand-in by laser onto a Bracer or into the room. Its look stays in
  // Customization → Keyboard.
  let keyboardArm = '';
  function renderControlsKeyboard() {
    const keyboard = keyboardSettings(), catalog = snapshot.keyboard_layouts, status = customizationStatus?.framework_keyboard;
    const pair = panelControls(false), native = !!pair && typeof pair.wrist === 'function';
    const arms = [['primary', pair?.wristSettings], ['secondary', pair?.secondaryWristSettings]].filter(([, s]) => s)
      .map(([id, s]) => [id, s, s.hand === 'right' ? 'Right' : 'Left']).sort((a, b) => a[2] === b[2] ? 0 : a[2] === 'Left' ? -1 : 1);
    group('Keyboard', () => {
      switchSetting('Use FrameWork Keyboard', keyboard.takeover, takeover => setKeyboard({takeover}),
        {hint:"Off: Steam's keyboard, where Steam puts it.", icon:'keyboard'});
      if (!keyboard.takeover) return;
      if (status?.wanted && !status.active && status.error && status.error !== 'waiting')
        block(node('p', "Using Steam's keyboard for now: " + status.error + '. FrameWork tries again by itself.', 'fw-muted'));
      if (catalog) {
        setting('Layout', segmented('Keyboard layout', catalog.order.map(layout => [layout, catalog.names[layout]]), keyboard.layout,
          layout => setKeyboard({layout}), false, true), '', {stack:true});
        setting('Layout on a Bracer', segmented('Keyboard layout on a Bracer', [['', 'Same'], ...catalog.order.map(layout => [layout, catalog.names[layout]])],
          keyboard.bracer_layout || '', bracer_layout => setKeyboard({bracer_layout}), false, true), '', {stack:true});
      }
      // Kept open: the pin under the keyboard sets the same (both Bracers share it).
      if (native && arms.length)
        switchSetting('Keep Keyboard Open', arms.some(([, s]) => s.keyboardKeep === true),
          keyboardKeep => { for (const [arm] of arms) pair.wrist({keyboardKeep, bracer:arm}); }, {hint:'Only its own close key closes it.'});
    });
    if (!keyboard.takeover) return;
    if (!native || !arms.length) {
      statusBanner('off', 'Keyboard places unavailable', 'Connect the Frame’s native panel to choose where the keyboard opens.'); return;
    }
    if (!arms.some(([id]) => id === keyboardArm)) keyboardArm = arms[0][0];
    const [id, wrist, side] = arms.find(([arm]) => arm === keyboardArm);
    const set = change => pair.wrist({...change, bracer:id});
    const room = wrist.keyboardRoom === true;
    const cm = value => (Math.round(value * 1000) / 10).toFixed(1) + ' cm', degrees = value => Math.round(value) + '°';
    const value = (key, fallback) => typeof wrist[key] === 'number' ? wrist[key] : fallback;
    group('Bracer Keyboard Button', () => {
      if (arms.length > 1) setting('Bracer', segmented('Keyboard Bracer', arms.map(([arm, , name]) => [arm, name]), keyboardArm,
        arm => { keyboardArm = arm; render(); }, false, true), '', {stack:true});
      setting('Opens', segmented(`${side} Bracer keyboard opens`, [['bracer', `On the ${side} Bracer`], ['room', 'In the Room']],
        room ? 'room' : 'bracer', where => set({keyboardRoom:where === 'room'}), false, true),
        room ? 'Where Move last put it, in front of you.' : 'Steam text boxes typed into from it stay on this Bracer.', {stack:true});
      if (!pair.remote) actions(action(room ? `Move ${side} Bracer’s Keyboard` : 'Move with the Laser', () => pair.wrist({keyboardMove:'bracer', bracer:id})));
    });
    if (!room) group(`Place on the ${side} Bracer`, () => {
      keyboardPlaceDiagram(wrist, side);
      const slider = (label, key, low, high, step, fallback, format) => setting(label, slideControl(label, low, high, step,
        value(key, fallback), format, next => set({[key]:next})), '', {stack:true});
      for (const [key, label, low, high, step, fallback, format] of [
        ['keyboardWidth', 'Width', .15, .8, .01, .4, cm],
        ['keyboardX', 'Across', -.6, .6, .005, 0, cm], ['keyboardY', 'Up', -.6, .6, .005, -.06, cm], ['keyboardZ', 'Out from the Arm', -.4, .5, .005, .04, cm],
        ['keyboardTilt', 'Tilt', -180, 180, 1, 0, degrees], ['keyboardTurn', 'Turn', -90, 90, 1, 0, degrees], ['keyboardRoll', 'Roll', -180, 180, 1, 0, degrees]])
        slider(label, key, low, high, step, fallback, format);
      actions(action('Reset Keyboard Place', () => set({keyboardWidth:.4, keyboardX:0, keyboardY:-.06, keyboardZ:.04,
        keyboardTilt:0, keyboardTurn:0, keyboardRoll:0})));
    });
    group('Everything Else', () => {
      setting("Steam's menus and games", null, 'Open the keyboard in the room, where Move last put it.');
      if (!pair.remote) actions(action("Move Steam's Keyboard", () => pair.wrist({keyboardMove:'steam'})));
    });
  }
  // The keyboard's place drawn two ways: facing the Bracer (across and up, roll), and from its
  // side (out from the arm and up, tilt). Corners as native's armKeyboardAt makes them.
  function keyboardPlaceDiagram(wrist, side) {
    const num = (key, fallback) => typeof wrist[key] === 'number' ? wrist[key] : fallback;
    const width = num('keyboardWidth', .4), height = width * .36, rad = Math.PI / 180;
    const turn = (a, b, deg) => { const c = Math.cos(deg * rad), s = Math.sin(deg * rad);
      return [a.map((v, i) => v * c + b[i] * s), b.map((v, i) => v * c - a[i] * s)]; };
    let x = [1, 0, 0], y = [0, 1, 0], z = [0, 0, 1];
    [y, z] = turn(y, z, num('keyboardTilt', 0)); [z, x] = turn(z, x, num('keyboardTurn', 0)); [x, y] = turn(x, y, num('keyboardRoll', 0));
    const foot = [num('keyboardX', 0), num('keyboardY', -.06), num('keyboardZ', .04)];
    const corner = (u, v) => foot.map((f, i) => f + x[i] * u * width / 2 + y[i] * v * height);
    const corners = [corner(-1, 0), corner(1, 0), corner(1, 1), corner(-1, 1)];
    const scale = 110, view = 0.62;   // metres shown each way from the Bracer
    const svg = svgNode('svg', {viewBox:'0 0 320 160', class:'fw-visor-map fw-keyboard-place', role:'img',
      'aria-label':`The keyboard's place on the ${side} Bracer`});
    const pane = (left, title, h, v, flip) => {
      const cx = left + 80, cy = 86, at = p => [cx + Math.max(-view, Math.min(view, p[h] * (flip ? -1 : 1))) * scale,
        cy - Math.max(-view, Math.min(view, p[v])) * scale];
      svg.appendChild(svgNode('rect', {x:left + 4, y:4, width:152, height:152, rx:10, fill:'none', stroke:'currentColor', 'stroke-opacity':.18}));
      const label = svgNode('text', {x:cx, y:20, 'text-anchor':'middle', 'font-size':11, fill:'currentColor', 'fill-opacity':.7});
      label.textContent = title; svg.appendChild(label);
      svg.appendChild(svgNode('line', {x1:left + 10, y1:cy, x2:left + 150, y2:cy, stroke:'currentColor', 'stroke-opacity':.12}));
      // The Bracer: its rail facing out (a column), or seen edge-on.
      svg.appendChild(h === 0 ? svgNode('rect', {x:cx - 4, y:cy - 18, width:8, height:22, rx:3, fill:'var(--fw-accent,#9d66ff)'})
        : svgNode('rect', {x:cx - 8, y:cy - 18, width:6, height:22, rx:2, fill:'var(--fw-accent,#9d66ff)'}));
      const points = corners.map(at).map(p => p.map(n => n.toFixed(1)).join(',')).join(' ');
      svg.appendChild(svgNode('polygon', {points, fill:'var(--fw-blue,#30b9ff)', 'fill-opacity':.25, stroke:'var(--fw-blue,#30b9ff)', 'stroke-width':1.5}));
      const [fx, fy] = at(foot);
      svg.appendChild(svgNode('circle', {cx:fx, cy:fy, r:2.5, fill:'var(--fw-blue,#30b9ff)'}));
    };
    pane(0, 'Facing the Bracer', 0, 1, false);
    pane(160, 'From the side', 2, 1, false);
    block(svg);
  }
  function renderControlsKnocks(conf, live) {
    const calibrating = live.calibration;
    group('Knocks', () => {
      switchSetting('Knocks', conf.knocks.enabled, on => controlsChange(['knocks', 'enabled'], on),
        {hint:'Knock a controller on something, twice or three times.'});
      if (!conf.knocks.enabled) return;
      // The helper's own check, when knocks can't hear a controller (framework_input checkKnockSense).
      const deaf = {no_controllers:'No controllers are connected.', no_roles:'SteamVR hasn’t given the controllers a hand yet.',
        no_poses:'SteamVR isn’t sending the controllers’ positions, so knocks can’t be heard.',
        no_right:'SteamVR isn’t sending the right controller’s position.', no_left:'SteamVR isn’t sending the left controller’s position.'}[live.knock_sense];
      if (deaf) content.appendChild(node('p', deaf, 'fw-error'));
      switchGrid(KNOCK_KINDS.map(([kind, label]) => [label, conf.knocks.kinds[kind],
        on => controlsChange(['knocks', 'kinds', kind], on), {aria:`Listen for knocks ${label.toLowerCase()}`}]));
      for (const [slot, label] of CONTROL_SLOTS.knocks) controlsActionPicker(conf, live, 'knocks', slot, label);
      if (live.scene?.key) switchSetting(`Ignore knocks in ${live.scene.name || 'this game'}`, live.scene_blocked,
        blocked => controlsRequest('controls_block_game', {blocked}), {hint:'For games where you hit things.'});
      const games = conf.knocks.blocked_apps.length;
      if (games) setting('Games without knocks', null, `${games} game${games > 1 ? 's' : ''}. Open one to change it.`);
    });
    if (conf.knocks.enabled) group('Calibration', () => renderCalibration(conf, live));
    group('Headset taps', () => {
      switchSetting('Headset taps', conf.taps.enabled, on => controlsChange(['taps', 'enabled'], on),
        {hint:'Tap the side of the headset with a finger. A sharp head turn can look like one, so it starts off.'});
      if (conf.taps.enabled) for (const [slot, label] of CONTROL_SLOTS.taps) controlsActionPicker(conf, live, 'taps', slot, label);
    });
  }
  const KNOCK_HOW = {
    together:'Hold both controllers, then tap them together once.',
    surface:'Hold a controller still just above a desk, a wall or your leg, then knock it down once.',
    headset:'Knock a controller once, lightly, against the side of the headset.'};
  const kindLabel = kind => (KNOCK_KINDS.find(([id]) => id === kind)?.[1] || kind).toLowerCase();
  // What each verdict means, and what to change. [good, text].
  function heardText(cal) {
    const last = cal.last || {};
    switch (last.heard) {
      case 'counted': return [true, `Counted (strength ${Math.round(last.peak)}, ${Math.round(last.need)} needed).`];
      case 'countdown': return [false, 'Too early: wait until it says Knock now.'];
      case 'no pause': return [false, 'Not counted: pause for a moment before each knock, then knock once.'];
      case 'moving': return [false, 'Not counted: the controller was moving. Hold it still first, then knock.'];
      case 'too gentle': return [false, 'Not counted: the swing was too small. Start a few centimetres away.'];
      case 'too soon': return [false, 'Not counted: too quick. Wait for the buzz, about a second, between knocks.'];
      case 'other kind': return [false, `Not counted: that felt like a knock ${kindLabel(last.kind)}. ${KNOCK_HOW[cal.kind]}`];
      case 'too light': return [false, `Not counted: too light (strength ${Math.round(last.peak)}, ` +
        `${Math.round(last.need)} needed). Knock a little harder.`];
      default: return [true, KNOCK_HOW[cal.kind]];
    }
  }
  function calibrationMeter(last) {
    // Half way is the strength needed; the bar is the last knock's.
    const meter = node('div', null, 'fw-cal-meter');
    meter.setAttribute('role', 'img');
    meter.setAttribute('aria-label', `Last knock strength ${Math.round(last.peak)}, ${Math.round(last.need)} needed`);
    const bar = node('span', null, 'fw-cal-bar' + (last.peak >= last.need ? ' fw-on' : ''));
    bar.style.width = Math.min(100, Math.round(50 * last.peak / Math.max(1, last.need))) + '%';
    return append(meter, bar, node('span', null, 'fw-cal-need'));
  }
  function renderCalibration(conf, live) {
    const cal = live.calibration;
    if (!cal) {
      block(node('p', 'Calibrating teaches Controls how you knock. It takes about a minute: ten single knocks, ' +
        'then a double knock to check. Each knock buzzes once if it counted and twice if it did not.', 'fw-muted'));
      for (const [kind, label] of KNOCK_KINDS) {
        const saved = conf.knocks.calibration[kind];
        setting(label, action('Calibrate', () => controlsRequest('controls_calibrate', {kind}), '', !live.running,
          'tab'), saved ? `Calibrated to you (strength ${Math.round(saved.peak)})` : 'Standard settings');
      }
      if (!live.running) block(node('p', 'Calibration needs SteamVR running.', 'fw-muted'));
      return;
    }
    const label = KNOCK_KINDS.find(([kind]) => kind === cal.kind)?.[1] || cal.kind;
    setting(`Calibrating: ${label}`, null, KNOCK_HOW[cal.kind]);
    const now = (text, good = true) => block(node('p', text, 'fw-cal-now' + (good ? '' : ' fw-cal-warn')));
    const dots = () => {
      const row = node('div', null, 'fw-cal-dots');
      row.setAttribute('role', 'img'); row.setAttribute('aria-label', `${cal.count} of ${cal.wanted} knocks counted`);
      for (let i = 0; i < cal.wanted; i++) row.appendChild(node('span', null, 'fw-cal-dot' + (i < cal.count ? ' fw-on' : '')));
      block(row);
    };
    const buttons = [];
    if (cal.state === 'recording') {
      if (cal.ready_in > 0) now(`Get ready… ${Math.ceil(cal.ready_in)}`);
      else now(`Knock now: ${cal.count} of ${cal.wanted}`);
      dots();
      if (cal.last) {
        const [good, text] = heardText(cal);
        block(node('p', text, good ? 'fw-cal-good' : 'fw-cal-warn'));
        if (cal.last.peak > 0 && cal.last.heard !== 'countdown') block(calibrationMeter(cal.last));
      } else block(node('p', 'Knock once, wait for the buzz, then knock again.', 'fw-muted'));
      block(node('p', `${cal.time_left} s left`, 'fw-muted'));
    } else if (cal.state === 'expired') {
      now(`Time ran out after ${cal.count} of ${cal.wanted} knocks.`, false);
      block(node('p', 'Nothing was changed. Start again when you are ready.', 'fw-muted'));
      buttons.push(action('Start again', () => controlsRequest('controls_calibrate', {kind:cal.kind})));
    } else if (cal.state === 'checking') {
      now('Ten knocks recorded. Now knock twice, the way you normally will.');
      dots();
      const check = cal.check || {};
      const text = check.state === 'other_kind' ? [false, `That was a knock ${kindLabel(check.heard_kind)}. ${KNOCK_HOW[cal.kind]} Twice.`] :
        check.state === 'wrong_count' ? [false, `Heard ${check.heard_count} knocks: knock exactly twice.`] :
        check.state === 'nothing' ? [false, 'Nothing heard in 30 seconds. Check again and knock a little harder, or record again.'] :
        [true, `Listening… ${cal.time_left} s`];
      block(node('p', text[1], text[0] ? 'fw-muted' : 'fw-cal-warn'));
      if (check.state === 'nothing') buttons.push(action('Check again', () => controlsRequest('controls_trial')));
      buttons.push(action('Record again', () => controlsRequest('controls_calibrate', {kind:cal.kind})));
    } else if (cal.state === 'saved') {
      now(`Saved. Knocks ${kindLabel(cal.kind)} now use your calibration.`);
      buttons.push(action('Undo', () => controlsRequest('controls_calibration_undo')));
      buttons.push(action('Done', () => controlsRequest('controls_calibration_cancel')));
    }
    if (cal.state !== 'saved') buttons.push(action('Cancel', () => controlsRequest('controls_calibration_cancel')));
    actions(...buttons);
  }
  function renderControlsMore(conf, live, auxApp, knockApp) {
    group('Feedback', () => switchGrid([
      ['Buzz', conf.feedback.haptics, on => controlsChange(['feedback', 'haptics'], on), {aria:'Buzz the controllers'}],
      ['Sounds', conf.feedback.sounds, on => controlsChange(['feedback', 'sounds'], on), {aria:'Play a sound'}]]));
    group('Brightness Steps', () => {
      const levels=conf.brightness_levels;
      setting('Number of Steps',segmented('Number of brightness steps',[[2,'2'],[3,'3'],[4,'4']],levels.length,count=>{
        const next=levels.slice(0,count);while(next.length<count)next.push(Math.max(40,next.at(-1)-20));
        controlsChange(['brightness_levels'],next);
      }),'A brightness action cycles through these values in order.');
      levels.forEach((value,index)=>{
        const set=next=>controlsChange(['brightness_levels'],levels.map((v,i)=>i===index?next:v));
        setting('Step '+(index+1),stepControl('Brightness step '+(index+1),value+'%',()=>set(value-5),()=>set(value+5),
          {canLess:value>40,canMore:value<125}),index===0?'The first brightness level in the cycle.':'');
      });
      actions(action('Restore 100 / 60 / 40%',()=>controlsChange(['brightness_levels'],[100,60,40])));
    });
    group('Commands', () => {
      for (const command of conf.commands) setting(command.name, trashButton('Remove ' + command.name, () =>
        controlsChange(['commands'], conf.commands.filter(item => item.id !== command.id))), command.argv.join(' '));
      content.appendChild(node('p', 'Programs in ~/.config/framework/commands on the Frame appear as actions too.', 'fw-muted'));
    });
    group('Motion recording', () => {
      const rec = live.recording;
      setting('Record 20 seconds', action(rec?.state === 'recording' ? 'Recording…' : 'Record',
        () => controlsRequest('controls_record'), '', !live.running || rec?.state === 'recording'),
        rec?.state === 'saved' ? `Saved to ${rec.path.split('/').pop()} in Logs` : rec?.state === 'failed' ? 'The recording failed.' :
          'If knocks are missed or heard when they should not be, record yourself knocking for a report.');
    });
    if (conf.osc) group('VRChat OSC', () => renderControlIntegration('integrations'));
  }
  function vrContext() {
    const status=tweaksStatus||{},pcVr=status.status?.vr;
    const streaming=status.streaming?status.streaming.active===true:true;
    // In the PC app these are set at any time (streaming or not, the Frame there or not): this PC's and
    // the Frame's each keep what SteamVR cannot take yet. The headset changes them while streaming.
    const desktop=status.desktop===true;
    const saved=!pcVr?.values&&status.pc_vr_saved?.values?status.pc_vr_saved:null;
    const frameSaved=!status.frame_vr?.values&&status.frame_vr_saved?.values?status.frame_vr_saved:null;
    const pc=pcVr?.values||saved?.values||null,frame=status.frame_vr?.values||frameSaved?.values||null;
    const sentence=text=>/[.!?]$/.test(text)?text:text+'.';  // the services' reasons may lack one
    const pcOffline=status.paired===false?'Pair the PC companion to use this setting.':!status.status?(desktop&&status.error?sentence(status.error):'The PC companion is unreachable.'):
      !pcVr?'Update the PC companion.':sentence(pcVr.reason||'SteamVR is not running on the PC.');
    const frameReason=sentence(status.frame_vr?.reason||'SteamVR is not running on the Frame.');
    const notStreaming='Start streaming from the PC to change this.';
    // The reasons are shown only on rows that are unavailable (see vrToggle).
    return {status,streaming,saved,frameSaved,pc,frame,frameReason,desktop,away:status.frame_away===true,
      pcLocked:!desktop&&(!streaming||!!saved),streamLocked:!desktop&&(!streaming||!!frameSaved),
      frameLocked:!desktop&&!!frameSaved,
      pcReason:saved?pcOffline+' Showing its last values.':!pc?pcOffline:!streaming&&!desktop?notStreaming:'',
      streamReason:frameSaved||!frame?frameReason:!streaming&&!desktop?notStreaming:''};
  }
  // Settings → General's streaming and eye tracking rows.
  function renderVrSettings() {
    if(!tweaksStatus){if(!tweaksLoading)refreshTweaks();statusBanner('off','Reading SteamVR settings…');return;}
    const {streaming,saved,frameSaved,pc,frame,pcReason,frameReason,streamReason,pcLocked,streamLocked,frameLocked,
      desktop,away}=vrContext();
    group('Streaming',()=>{
      // Why rows are locked, once at the top rather than under every row.
      const reasons=[...new Set([pcLocked||!pc?pcReason:'',streamLocked||!frame?streamReason:''].filter(Boolean))];
      if(reasons.length)block(node('p',reasons.join(' '),'fw-muted'));
      vrToggle('Multi-Link streaming','multilink',pc,'','Use the Wireless Adapter and Wi-Fi together.',pcLocked);
      vrStepper('Foveated area','foveated_angle',pc,{min:-20,max:20,step:2,less:'More detail',more:'More area',
        format:v=>v===0?'Default':(v>0?'+':'')+v+'°'},'','Adjust the sharp area that follows your gaze.',pcLocked);
      vrToggle('Foveated sharpening','foveated_sharpening',frame,'','Sharpen the running app where you look.',streamLocked);
      vrToggle('Sharpen before encoding','encode_sharpening',pc,'','Apply FidelityFX CAS on the PC before encoding.',pcLocked);
      if(pc?.encode_sharpening)vrStepper('Sharpening strength','encode_sharpening_strength',pc,
        {min:0,max:1,step:.05,less:'Softer',more:'Sharper',format:v=>v.toFixed(2)},'','',pcLocked);
      vrChoice('Highlight foveated areas','highlight_foveated',frame,[[0,'Off'],[1,'On'],[2,'Solid']],'','Show the areas while tuning.',streamLocked);
    },saved?'Last known PC settings':streaming?'Applies to the active stream':desktop?'Applies to the next stream':'Not streaming');
    group('Eye Tracking',()=>{
      const reasons=[...new Set([frameLocked||!frame?frameReason:'',pcLocked||!pc?pcReason:''].filter(Boolean))];
      if(reasons.length)block(node('p',reasons.join(' '),'fw-muted'));
      vrToggle('Eye tracking','eye_tracking',frame,'','Use the headset’s eye tracking.',frameLocked);
      if(frame?.eye_tracking!==false){
        vrChoice('Dominant eye','dominant_eye',frame,[[0,'Left'],[1,'Right']],'','Used for screenshots and the spectator view.',frameLocked);
        vrToggle('Track dominant eye only','dominant_eye_only',frame,'','Ignore the other eye.',frameLocked);
      }
      vrToggle('Share with PC apps','share_eye_tracking',pc,'',
        'Allow PC apps to read eye tracking during streaming.',pcLocked);
    },away&&frame?'Sent when the Frame answers':frameSaved&&!desktop?'Last known settings':'');
  }
  function renderControlIntegration(section) {
    // (Called for screenshots, then the integrations: one notice while their settings load.)
    if(!controlsStatus){if(!controlsLoading)refreshControls();if(section==='screenshots')statusBanner('off','Reading screenshot and integration settings…');return;}
    if(controlsStatus.error){if(section==='screenshots')statusBanner('off',controlsStatus.error);return;}
    const conf=controlsStatus.settings;
    if(!conf?.screenshots)return;
    if(section==='screenshots'){
      group('Screenshots',()=>{
        switchSetting('Save to Steam',conf.screenshots.to_steam,on=>controlsChange(['screenshots','to_steam'],on),
          {hint:'Add captured screenshots to Steam’s screenshot library.'});
        if(typeof conf.screenshots.to_pc==='boolean')switchSetting('Copy to PC',conf.screenshots.to_pc,on=>controlsChange(['screenshots','to_pc'],on),
          {hint:'Copy each screenshot to the Screenshots folder in FrameWork’s folder on the paired PC, once it can be reached.'});
      });
      // Last, as on the Recording tab. Empty: the Screenshots folder in FrameWork's root folder.
      group('Save Folder',()=>{
        const inRoot=contentRoot()+'/Screenshots';
        const input=field(inRoot,conf.screenshots.folder||'','controls-screenshots');input.setAttribute('aria-label','Screenshot folder');
        block(fieldRow(input,saveButton('Save screenshot folder',()=>controlsChange(['screenshots','folder'],input.value.trim().replace(/\/+$/,'')))));
      });
    }
    // Controls → Preferences: where VRChat's mute action sends (inside the group it is called in).
    if(section==='integrations'&&conf.osc){
      const host=field('auto',conf.osc.host,'controls-osc-host');host.setAttribute('aria-label','VRChat PC address');
      const port=field('9000',String(conf.osc.port),'controls-osc-port');port.type='number';port.min=1;port.max=65535;port.setAttribute('aria-label','VRChat OSC port');
      setting('OSC Destination',null,'Address and port. Auto uses the paired PC. Enable OSC in VRChat to use the mute action.');
      block(fieldRow(host,port,saveButton('Save VRChat address',()=>controlsRequest('set_controls',
        {changes:[[['osc','host'],host.value.trim()||'auto'],[['osc','port'],Number(port.value)]]}))));
    }
  }
  // Capture: recording what the wearer sees (framework/recorder.py), and the screenshot settings.
  const CAPTURE_QUALITY=[['high','High'],['medium','Medium'],['low','Low']];
  function captureState(){return snapshot?.capture||{};}
  function recordingTime(state=captureState()){
    const seconds=state.recording?Math.max(0,Math.floor(Date.now()/1000-(state.since||Date.now()/1000))):0;
    const h=Math.floor(seconds/3600),m=Math.floor(seconds/60)%60,s=seconds%60;
    return (h?h+':'+String(m).padStart(2,'0'):String(m))+':'+String(s).padStart(2,'0');
  }
  let captureTimerElement=null,captureCopyElement=null;
  function setRecording(changes){return request('set_recording',{changes});}
  function toggleRecording(){return request('capture_toggle',{});}
  function setCaptureParts(parts){return request('set_capture_parts',{parts});}
  // Capture: two parts, each switched on its own and with its own tab (one on: its tab opens).
  function renderCapture(){
    const parts=captureParts(),state=captureState(),rec={fps:30,quality:'high',codec:'hevc',audio:true,microphone:false,to_pc:false,
      block_passthrough:true,folder:'',
      ...(snapshot?.config?.modules?.capture?.recording||{})};
    captureTimerElement=null;captureCopyElement=null;
    leadGroup('Capture',()=>{
      switchSetting('Recording Capture',parts.record,record=>setCaptureParts({record}),{aria:'Enable Recording Capture',icon:'record'});
      switchSetting('Screenshot Capture',parts.screenshots,screenshots=>setCaptureParts({screenshots}),{aria:'Enable Screenshot Capture',icon:'camera'});
    });
    const tabs=[...(parts.record?[['recording','Recording']]:[]),...(parts.screenshots?[['screenshots','Screenshots']]:[])];
    if(!tabs.length)return;
    const tab=subnav('capture','Capture sections',tabs);
    if(tab==='screenshots'){renderControlIntegration('screenshots');return;}
    group('Recording',()=>{
      const button=action(null,toggleRecording,state.recording?'fw-danger fw-record-button':'fw-record-button');
      append(button,glyph(state.recording?'record_stop':'record'),node('span',state.recording?'Stop':'Record'));
      button.setAttribute('aria-label',state.recording?'Stop recording':'Start recording');
      const line=state.recording?'Recording '+recordingTime(state):state.stopping?'Saving the recording…':state.error?state.error:state.last?'Saved '+state.last:'Ready';
      const row=setting(state.recording?'Recording':'Not Recording',button,line,{cls:state.recording?'fw-recording':''});
      const text=row.children[0];
      if(state.recording)captureTimerElement=text.children[text.children.length-1];
      const copy=state.copy||{};
      if(rec.to_pc&&(copy.sending||copy.error)){const line=node('p',copy.sending?`Copying ${copy.sending} to the PC… ${Math.round((copy.progress||0)*100)}%`:
        'Copy to PC waiting: '+copy.error,'fw-muted');block(line);if(copy.sending)captureCopyElement=line;}
      setting('Frame Rate',segmented('Frame rate',[[30,'30 fps'],[60,'60 fps']],rec.fps,fps=>setRecording({fps}),state.recording));
      setting('Quality',segmented('Quality',CAPTURE_QUALITY,rec.quality,quality=>setRecording({quality}),state.recording));
      setting('Format',segmented('Video format',[['hevc','H.265'],['h264','H.264']],rec.codec,codec=>setRecording({codec}),state.recording),
        '',{why:rec.codec==='hevc'?'':'Larger files; plays everywhere.'});
      switchSetting('Record Sound',rec.audio,audio=>setRecording({audio}),{disabled:state.recording});
      switchSetting('Record Microphone',rec.microphone,microphone=>setRecording({microphone}),{disabled:state.recording});
      switchSetting('Copy to PC',rec.to_pc,to_pc=>setRecording({to_pc}),
        {hint:'To the Recordings folder in FrameWork’s folder on the paired PC.',aria:'Copy recordings to PC'});
    });
    group('Privacy',()=>{
      switchSetting('Block Passthrough while Recording',rec.block_passthrough,block_passthrough=>setRecording({block_passthrough}),
        {hint:'Passthrough stays off until you stop, and your room never shows in a recording.'});
    });
    group('Save Folder',()=>{
      const inRoot=contentRoot()+'/Recordings';
      const input=field(inRoot,rec.folder||'','capture-folder');input.setAttribute('aria-label','Recording folder');
      block(fieldRow(input,saveButton('Save recording folder',()=>setRecording({folder:input.value.trim().replace(/\/+$/,'')}))));
    });
  }
  // Settings → General, after streaming and eye tracking (once Tweaks): the tracking sent over OSC,
  // SteamVR compatibility, and the PC Desktop's capture. renderVrSettings shows the notice while loading.
  function renderPcSettings() {
    if(!tweaksStatus)return;
    const vr=vrContext();
    group('OSC',()=>{
      vrToggle('Send tracking over OSC','osc',vr.pc,vr.pcReason,'Share tracking with OSC-compatible PC apps.'+
        (vr.pcLocked?' Available while streaming.':''),vr.pcLocked);
      if(vr.pc?.osc)vrToggle('Include face tracking over OSC','osc_face',vr.pc,vr.pcReason,'',vr.pcLocked);
    });
    group('SteamVR Compatibility',()=>vrToggle('Disable floor reflections','floor_reflections',vr.pc,vr.pcReason,
      'Avoid a Linux SteamVR crash when the dashboard or laser appears. Fully applies after SteamVR restarts.',vr.pcLocked,true));
    renderPcDesktop(tweaksStatus);
  }

