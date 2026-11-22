  // A list of on/off settings in two columns (modules, Command Bar items).
  function switchGrid(items) {
    const grid = node('div', null, 'fw-set-grid'), outer = content;
    content = grid;
    try { for (const [label, checked, apply, options] of items) switchSetting(label, checked, apply, options); }
    finally { content = outer; }
    return content.appendChild(grid);
  }
  // Settings: General (interface sounds, streaming, eye tracking), Panel (appearance, Command
  // Bar, docking, apps), Bracers, and System (modules, monitors, storage, backup, version).
  let monitorService = null, monitorServiceBusy = false;
  async function refreshMonitorService() {
    if (monitorServiceBusy) return;
    monitorServiceBusy = true;
    const reply = await call('screens_service_status');
    monitorServiceBusy = false;
    monitorService = reply.ok ? reply.value : {error:reply.error || 'PC unavailable'};
    if (visible && page === 'manage') render();
  }
  async function setMonitorService(enabled) {
    if (monitorServiceBusy) return;
    monitorServiceBusy = true; render();
    const reply = await call('screens_service_enabled', {enabled});
    monitorServiceBusy = false;
    if (reply.ok) { monitorService = reply.value; error = ''; render(); }
    else setError(reply.error || 'PC monitor service could not be changed');
  }
  // Space between the active window and a panel or Command Bar docked beside or above it (cm).
  function gapSetting(key, label) {
    const value = typeof dock()[key] === 'number' ? dock()[key] : 3;
    const set = next => request('set_panel_gaps', {[key]:Math.round(Math.max(0, Math.min(15, next)) * 10) / 10});
    setting(label, stepControl(label, value.toFixed(1) + ' cm', () => set(value - 0.5), () => set(value + 0.5),
      {lessLabel:'smaller', moreLabel:'larger', canLess:value > 0, canMore:value < 15}));
  }
  // The Command Bar: its own feature (Settings → Command Bar in the headset; Frame Controls →
  // Command Bar on the PC): on or off, its sizes and items, and where it docks.
  function renderBarSettings(panelHost) {
    group('Command Bar', () => {
      switchSetting('Command Bar', stripEnabled(), enabled => request('set_module_enabled', {module_id:'control_strip', enabled}),
        {aria:'Enable Command Bar module', hint:'Status and quick controls above the panel.'});
      if (!stripEnabled()) return;
      switchSetting('Hide Migrated System Tools', snapshot.config.modules.control_strip?.hide_tray !== false,
        enabled => request('set_strip_hide_tray', {enabled}), {hint:"Hides Steam's own taskbar icons for the items the bar shows."});
      setting('Clock Size', sizeControl('clock', clockSize(), size => request('set_clock_size', {size}), 'fwClockSize'),
        '', {group:'Clock Size'});
      setting('Battery Size', sizeControl('battery', batterySize(), size => request('set_battery_size', {size}), 'fwBatterySize'),
        '', {group:'Battery Size'});
    });
    if (!stripEnabled()) return;
    group('Command Bar Items', () => {
      switchGrid([['clock', 'Clock'], ['wifi', 'Wi-Fi'], ['bluetooth', 'Bluetooth'],
        ['airplane', 'Airplane Mode'], ['audio', 'Audio'], ['room_view', 'Room View'], ['playspace', 'Playspace'],
        ['streaming', 'PC Streaming'], ['notifications', 'Notifications'], ['battery', 'Battery']]
        .map(([id, label]) => [label, stripItem(id), enabled => request('set_strip_item', {item:id, enabled}),
          {aria:`Show ${label} on the Command Bar`, data:{fwStripItem:id}}]));
    });
    if (!panelHost) return;
    const native = panelHost;
    group('Docking', () => {
      gapSetting('bar_gap', 'Command Bar Gap');
      // A Command Bar docked above the window can span the window's whole width (room for more controls).
      const across = native.stripDock === 3;
      // A width dragged at the bar's right end is neither: Panel brings back the panel's width.
      const width = across ? 'window' : !native.stripSized ? 'panel' : '';
      setting('Command Bar Width', segmented('Command Bar Width', [
        ['panel', 'Panel', 'Command Bar as wide as the panel'],
        ['window', 'Window', 'Command Bar across the top of the window']], width,
        next => native.stripPlace?.(next === 'window' ? 3 : 1)), 'Window spans the top of the window while docked.');
      // The Command Bar's own button returns it too; this one is here in case the bar is out of reach.
      if (native.stripDetached && native.strip) actions(action('Return Command Bar', () => native.strip(false)));
      block(node('p', native.remote ? 'These change the Command Bar in the headset; dock it there by dropping it above ' +
        'the window.' : "Dock by dropping the Command Bar just above the window's left end, middle or right end. A " +
        'detached bar can be resized by holding and moving its right end.', 'fw-muted'));
    });
  }
  // The Visor: FrameWork modules held in view (framework/visor.py). Its button chord turns
  // interaction on and off so a game keeps the controllers the rest of the time.
  const VISOR_PLACES = [['top-left','↖','Top left'],['top','↑','Top'],['top-right','↗','Top right'],
    ['left','←','Left'],null,['right','→','Right'],['bottom-left','↙','Bottom left'],['bottom','↓','Bottom'],
    ['bottom-right','↘','Bottom right']];
  // The Command Bar and the Panel mount in slots (top or bottom, left or right); the clock and
  // battery cards, shown while the Command Bar is not, go at any of eight places.
  const VISOR_ITEMS = [
    ['bar','Command Bar','Grows away from its slot as its cards open: down from the top, up from the bottom. It carries the clock and battery.',
      [['top','Top','Command Bar at the top of the view'],['bottom','Bottom','Command Bar at the bottom of the view']]],
    ['panel','Panel','Waits as the FrameWork button, which opens the Visor\'s own Panel beside it (toward the middle and down unless set below), its rail next to the button. Click the button again to close it; it also closes when interaction turns off. Its grip moves the open Panel on its own; Move Modules moves the button.',
      [['left','Left','Panel at the left of the view'],['right','Right','Panel at the right of the view']]],
    ['clock','Clock','A card with the time, while the Command Bar is not on the Visor.'],
    ['battery','Battery','A card with the headset’s charge, while the Command Bar is not on the Visor.'],
    ['diagnostics','Diagnostics','A card with SteamVR’s frame timing, as its performance graph shows it: the game’s frame rate, ' +
      'CPU and GPU frame times against the frame’s budget, how many frames were reprojected or dropped, and a graph of each ' +
      '(amber over budget or reprojected, red dropped). An aux button can show and hide it.'],
    ['system','System','A card with the Frame’s CPU and GPU load, their temperatures and memory in use.'],
    ['controllers','Controllers','A card with each controller’s battery, once SteamVR sees them.'],
    ['network','Network','A card with the Wi-Fi signal, band and speed, and whether a PC stream is running.'],
    ['notifications','Notifications','A card with Steam’s latest notification. It shows for 10 seconds when one arrives, ' +
      'and the latest while interacting; on Look, the latest whenever you look toward it.']];
  // The eye tracking's state for Look modules (the native panel's report).
  const VISOR_GAZE = {
    off:'Set a module’s Visible to Look to show it when you look into its zone.',
    waiting:'Waiting for eye tracking. It starts once the headset is on; check Eye Tracking is on in Settings → General.',
    tracking:'Eye tracking is working.',
    unavailable:'Eye tracking is not available: SteamVR did not give FrameWork the gaze. Update SteamVR, then FrameWork.'};
  const VISOR_BUTTON_NAMES = {grip:'Grip', trigger:'Trigger', thumbstick:'Stick Click', bumper:'Bumper', a:'A', b:'B',
    x:'X', y:'Y', menu:'Menu', view:'View', dpad_up:'D-pad Up', dpad_down:'D-pad Down', dpad_left:'D-pad Left',
    dpad_right:'D-pad Right'};
  function visorButtonName(id) {
    const [hand, name] = id.split('.');
    const label = name === 'thumbstick' ? (hand === 'left' ? 'L3' : 'R3') : VISOR_BUTTON_NAMES[name] || name;
    return (hand === 'left' ? 'Left ' : 'Right ') + label;
  }
  function setVisor(changes) { return request('set_visor', {changes}); }
  // A module's place: a slot, or Free (kept where it is now, then moved by dragging).
  function setVisorPlace(item, place) {
    return setVisor({items:{[item]:place === 'free' ? {place, at:visorCurrentAt(snapshot.visor, item)} : {place}}});
  }
  function visorPlaces(item, current, disabled = false) {
    const grid = node('div', null, 'fw-visor-places');
    grid.setAttribute('role', 'group'); grid.setAttribute('aria-label', 'Visor place for ' + item);
    // The middle of the grid: Free.
    for (const place of VISOR_PLACES.map(p => p || ['free', '✥', 'Free: where you put it'])) {
      const [value, arrow, label] = place, chosen = value === current.place;
      const btn = action(arrow, () => { if (!chosen) setVisorPlace(item, value); }, chosen ? 'fw-on' : '', disabled);
      btn.setAttribute('aria-label', label); btn.setAttribute('aria-pressed', String(chosen));
      grid.appendChild(btn);
    }
    return grid;
  }
  function renderVisorSettings() {
    const visor = snapshot?.visor;
    if (!visor) { statusBanner('off', 'Visor unavailable', 'Update FrameWork on the Frame to use the Visor.'); return; }
    const off = !visor.enabled, chord = visor.chord || {buttons:[], hold_ms:2000};
    group('Visor', () => {
      switchSetting('Visor', visor.enabled, enabled => setVisor({enabled}), {aria:'Visor',
        hint:'FrameWork in view wherever you look. Hold the button chord to point at it; it lets the controllers go again ' +
          'with the same chord or when left unused.'});
      if (!off) block(node('p', visor.armed ? 'Interaction is on now.' : 'Interaction is off: the controllers are with the game.',
        'fw-muted'));
      if (!off) switchSetting('Move Modules', visor.unlocked === true, on => request('visor_unlock', {on}), {aria:'Unlock the Visor',
        hint:'Unlocked, every module shows in the headset and the laser moves it: point at it, hold the trigger, move it, let go. ' +
          'It turns interaction on; switching this off, or interaction turning off, locks the Visor again.' +
          (desktopControls ? ' Here, drag modules on the map beside this instead.' : '')});
      setting('Follow', segmented('Visor follow', [['hard','Hard','Hard follow: fixed in view'],
        ['soft','Soft','Soft follow: catches up once you turn your head']], visor.follow || 'hard', follow => setVisor({follow}), off),
        'Hard stays fixed in view. Soft waits until you turn past a few degrees, then catches up.');
      setting('Distance', slideControl('Visor distance', 0.5, 2, 0.1, visor.distance, value => value.toFixed(1) + ' m',
        distance => setVisor({distance}), off));
    });
    group('Visor Edges', () => {
      const edges = visor.edges || {side:30, top:20, bottom:20};
      const degrees = value => value + '°';
      setting('Sides', slideControl('Visor side edges', 10, 60, 1, edges.side ?? 30, degrees,
        side => setVisor({edges:{side}}), off), 'The Panel and the left and right places sit here.');
      setting('Top', slideControl('Visor top edge', 5, 50, 1, edges.top ?? 20, degrees,
        top => setVisor({edges:{top}}), off));
      setting('Bottom', slideControl('Visor bottom edge', 5, 50, 1, edges.bottom ?? 20, degrees,
        bottom => setVisor({edges:{bottom}}), off));
      block(node('p', 'How far out the Visor reaches, in degrees from the middle of your view. Set each to the edge of what ' +
        'you can see: a frame shows where the edges are for a few seconds after each change.', 'fw-muted'));
    });
    const looks = VISOR_ITEMS.some(([item]) => visor.items?.[item]?.on !== false && visor.items?.[item]?.show === 'look');
    group('Look', () => {
      const look = visor.look || {dwell_ms:300, linger_ms:1500};
      block(node('p', VISOR_GAZE[looks ? (visor.gaze || 'waiting') : 'off'], visor.gaze === 'unavailable' && looks ? 'fw-error' : 'fw-muted'));
      // Calibration: targets in the headset to look at in turn; the fit corrects every look after.
      const progress = visor.calibration, fitted = !!look.calibration, running = progress?.state === 'running';
      const calibrate = action(running ? 'Cancel' : fitted ? 'Calibrate Again' : 'Calibrate',
        () => request('visor_calibrate', {on:!running}), running ? '' : 'fw-on', off && !running);
      calibrate.setAttribute('aria-label', running ? 'Cancel the eye tracking calibration' : 'Calibrate eye tracking');
      // The quick check: five targets, for how the headset sits now (kept on top of the calibration).
      const check = running ? null : action('Quick Check', () => request('visor_calibrate', {on:true, quick:true}), '', off);
      if (check) check.setAttribute('aria-label', 'Quick check of the eye tracking');
      const reset = fitted && !running ? action('Reset', () => setVisor({look:{calibration:null}}), '', off) : null;
      if (reset) reset.setAttribute('aria-label', 'Reset the eye tracking calibration');
      const quick = progress?.check === true, of = progress?.of ?? (quick ? 5 : 25);
      const drift = look.calibration?.drift;
      const status = running ? `Look at each target until it moves: ${Math.min((progress.step ?? 0) + 1, of)} of ${of}.` :
        progress?.state === 'failed' ? (quick ? 'Quick check failed: ' : 'Calibration failed: ') + (progress.reason || 'try again') + '.' :
        progress?.state === 'done' && quick && fitted ? `Checked: looks were off by ${progress.before}° on average, now ${progress.after}°.` :
        progress?.state === 'done' && fitted ? `Calibrated${progress.curved ? ', fitted to every target' : ''}: looks were off by ` +
          `${progress.before}° on average, now ${progress.after}° (on targets left out of the fit).` :
        fitted ? 'Calibrated' + (drift ? `, and checked (turned ${drift.roll}°, moved ${drift.x}° and ${drift.y}°).` : '.') :
        'Not calibrated: you may need to look past a module to show it.';
      setting('Calibration', line(calibrate, ...(check ? [check] : []), ...(reset ? [reset] : [])),
        status + (running ? '' : ' Calibrate: a target shows at 25 places in turn, out to the corners (about 45 seconds); ' +
          'look at each until it moves. Quick Check: five targets (about 10 seconds) for how the headset sits now, kept on ' +
          'top of the calibration: run it after putting the headset on, or when the ring seems off. The gaze ring then shows ' +
          'where the Visor sees you look for 10 seconds.'));
      // The gaze ring: where the Visor sees you look, and how much a look forgives.
      setting('Gaze Ring', slideControl('Gaze ring size', 0, 15, 1, look.ring ?? 3, value => value === 0 ? 'Point' : value + '°',
        ring => setVisor({look:{ring}}), off),
        'A module on Look shows once any part of the ring is in its zone: a larger ring is more forgiving. Once shown, ' +
        'looking at it keeps it.');
      setting('Show Ring', segmented('Show the gaze ring', [['moving','Moving','While Move Modules is on'],['always','Always'],
        ['never','Never']], look.ring_show || 'moving', ring_show => setVisor({look:{ring_show}}), off),
        'Always shows it in the headset wherever you look, to check the eye tracking.');
      setting('Look For', slideControl('Look time', 0, 2, 0.1, (look.dwell_ms ?? 300) / 1000,
        value => value === 0 ? 'Instant' : value.toFixed(1) + ' s', value => setVisor({look:{dwell_ms:Math.round(value * 10) * 100}}), off),
        'How long a look into a zone takes to show its module.');
      setting('Stays For', slideControl('Stay time after looking away', 0, 10, 0.5, (look.linger_ms ?? 1500) / 1000,
        value => value.toFixed(1) + ' s', value => setVisor({look:{linger_ms:Math.round(value * 10) * 100}}), off),
        'After you look away.');
    });
    group('Button Chord', () => {
      const chosen = new Set(chord.buttons || []);
      const toggleButton = id => {
        const next = chosen.has(id) ? [...chosen].filter(b => b !== id) : [...chosen, id];
        if (next.length >= 1 && next.length <= 4) setVisor({chord:{buttons:next}});
      };
      for (const hand of ['left', 'right']) {
        const row = node('div', null, 'fw-visor-chord');
        row.setAttribute('role', 'group'); row.setAttribute('aria-label', (hand === 'left' ? 'Left' : 'Right') + ' hand buttons');
        for (const name of visor.buttons?.[hand] || []) {
          const id = hand + '.' + name, on = chosen.has(id);
          const full = !on && chosen.size >= 4, last = on && chosen.size === 1;
          const btn = action(visorButtonName(id).replace(/^(Left|Right) /, ''), () => toggleButton(id), on ? 'fw-on' : '',
            off || full || last);
          btn.setAttribute('aria-label', visorButtonName(id)); btn.setAttribute('aria-pressed', String(on));
          row.appendChild(btn);
        }
        setting(hand === 'left' ? 'Left Hand' : 'Right Hand', row, '', {stack:true});
      }
      setting('Hold For', slideControl('Chord hold time', 0, 5, 0.1, (chord.hold_ms ?? 2000) / 1000,
        value => value === 0 ? 'Instant' : value.toFixed(1) + ' s', value => setVisor({chord:{hold_ms:Math.round(value * 10) * 100}}), off),
        'Instant turns interaction on as soon as every button is down.');
      setting('Turn Off After', slideControl('Turn interaction off after', 0, 120, 5, visor.idle_seconds ?? 20,
        value => value === 0 ? 'Never' : value + ' s', idle_seconds => setVisor({idle_seconds}), off),
        'Unused for this long, the Visor lets the controllers go.');
      block(node('p', 'Chord: ' + [...chosen].map(visorButtonName).join(' + ') + '. Up to four buttons. The game still sees ' +
        'these presses, so pick buttons it does not need while you hold them.', 'fw-muted'));
    });
    for (const [item, label, hint, slots] of VISOR_ITEMS) {
      // (An older FrameWork on the Frame has no such card.)
      if (VISOR_CARDS.includes(item) && !visor.items?.[item]) continue;
      const current = visor.items?.[item] || {};
      group(label, () => {
        switchSetting('Show ' + label, current.on !== false, on => setVisor({items:{[item]:{on}}}),
          {hint, aria:'Show ' + label + ' on the Visor', disabled:off});
        if (current.on === false) return;
        const freeHint = current.place === 'free' ? `Free, at ${visorDegrees(current.at?.x)}° across and ${visorDegrees(current.at?.y)}° up. ` +
          (desktopControls ? 'Drag it on the map to move it.' : 'Turn on Move Modules to drag it.') : '';
        if (slots) setting('Slot', segmented(label + ' slot', [...slots, ['free', 'Free', label + ' where you put it']], current.place,
          place => setVisorPlace(item, place), off), freeHint);
        else setting('Place', visorPlaces(item, current, off), freeHint || 'Where in view; the middle is Free.');
        setting('Visible', segmented(label + ' visible', [['always','Always'],['armed','Interacting'],
          ['look','Look','Shown when you look toward it']], current.show || 'always', show => setVisor({items:{[item]:{show}}}), off),
          'Interacting: only while the chord has interaction on. Look: when you look into its zone (eye tracking), ' +
          'and while interacting.');
        if (current.show === 'look') {
          const zone = {left:6, right:6, up:6, down:6, ...(current.zone || {})}, sides = Object.values(zone);
          const same = sides.every(v => v === sides[0]);
          setting('Look Zone', slideControl(label + ' look zone', 0, VISOR_ZONE_LIMIT, 1, same ? sides[0] : Math.round(sides.reduce((a, b) => a + b) / 4),
            value => value + '°', value => setVisor({items:{[item]:{zone:{left:value, right:value, up:value, down:value}}}}), off),
            'How far round it a look counts, within the edges' + (same ? '.' : ' (its sides differ; this sets all four).') +
            (desktopControls ? ' Drag a side of its zone on the map to set that side alone.' :
              ' Turn on Move Modules to see the zones in the headset.'));
        }
        if (item === 'panel') {
          // Where the open Panel stands: beside its button, or where it was moved on its own.
          const openAt = current.open_at;
          const beside = action('Beside the Button', () => setVisor({items:{panel:{open_at:null}}}), '', off || !openAt);
          beside.setAttribute('aria-label', 'Open the Visor\'s Panel beside its button again');
          setting('Panel Place', beside, openAt ?
            `Moved on its own: its corner by the rail at ${visorDegrees(openAt.x)}° across and ${visorDegrees(openAt.y)}° up. ` +
              'It opens there; its button stays where it is.' :
            'Beside its button. Hold the open Panel\'s grip to move it on its own (or point and drag with Move Modules on).');
          // Which way the Visor's Panel opens from its button (or from where it was moved): across and up or down.
          const expand = {x:'auto', y:'auto', ...(current.expand || {})};
          setting('Opens Across', segmented('Panel opens across', [['auto','Auto','Toward the middle of the view'],
            ['left','Left'],['right','Right']], expand.x, x => setVisor({items:{panel:{expand:{x}}}}), off),
            'Auto opens toward the middle of the view.');
          setting('Opens Up or Down', segmented('Panel opens up or down', [['auto','Auto','Up below the middle of the view, else down'],
            ['down','Down'],['up','Up']], expand.y, y => setVisor({items:{panel:{expand:{y}}}}), off),
            'Down: its top level with the button. Up: its bottom level with the button, for a button low in view. ' +
            'Auto opens up when the button is below the middle of the view.');
        }
        setting('Opacity', slideControl(label + ' opacity', 20, 100, 5, current.opacity ?? 100, value => value + '%',
          opacity => setVisor({items:{[item]:{opacity}}}), off));
      });
    }
  }
  // Frame Controls → Visor, its VR Preview: a map of the wearer's view as the headset draws it,
  // on the Visor's plane a metre out (flat, so the edges' frame is the rectangle the headset shows,
  // and straight lines stay straight). Everything is placed as native/overlay/visor.hpp places it,
  // at a metre (the Visor scales with its distance, so the picture is the same at any): slots with
  // outer edges on the edges, rows growing inward, free modules at their `at`, each surface turned
  // to face the eye. The Look modules' zones are drawn as the headset tests them. Dragging a
  // module places it freely; dragging a zone's side sets how far it reaches.
  // (As native/overlay/visor.hpp sizes them: metres at a metre.)
  const VISOR_SIZES = {panel:[0.07, 0.07], clock:[0.12, 0.048], battery:[0.10, 0.048], bar:[0.30, 0.05],
    diagnostics:[0.22, 0.13], system:[0.17, 0.075], controllers:[0.15, 0.048], network:[0.17, 0.06], notifications:[0.24, 0.06]};
  const VISOR_CARDS = ['diagnostics', 'system', 'controllers', 'network', 'notifications'];
  const VISOR_SHOW_NAMES = {always:'Always', armed:'Interacting', look:'Look'};
  const VISOR_UNIT = 100;                        // map units for a metre on the plane
  const VISOR_MARGIN = 0.14;                     // the map shows this much (metres on the plane) round the edges
  const VISOR_ZONE_LIMIT = 30;
  let visorDrag = null;                          // a module, or a zone's side, being dragged on the map
  // A free module's place as shown: to a tenth of a degree.
  const visorDegrees = value => Math.round((Number(value) || 0) * 10) / 10 || 0;
  const visorDeg = radians => radians * 180 / Math.PI, visorTan = degrees => Math.tan(degrees * Math.PI / 180);
  // How far from the middle a surface `size` across stands for its outer edge to be on the edge
  // at `edgeTan` (it faces the eye): as the headset works it out.
  function visorInside(edgeTan, size) {
    const edge = Math.atan(edgeTan);
    let centre = edge;
    for (let i = 0; i < 4; ++i) centre = edge - Math.atan(size / 2 * Math.cos(centre));
    return Math.max(0, Math.tan(centre));
  }
  // The corners, seen from the eye on the plane, of a surface w x h centred at (x, y) on it and
  // turned to face the eye.
  function visorCorners(x, y, w, h) {
    const len = Math.hypot(x, y, 1), z = [-x / len, -y / len, 1 / len];
    const across = Math.hypot(z[2], z[0]), ax = [z[2] / across, 0, -z[0] / across];
    const ay = [z[1] * ax[2] - z[2] * ax[1], z[2] * ax[0] - z[0] * ax[2], z[0] * ax[1] - z[1] * ax[0]];
    return [[-0.5, -0.5], [0.5, -0.5], [0.5, 0.5], [-0.5, 0.5]].map(([i, j]) => {
      const p = [x + ax[0] * w * i + ay[0] * h * j, y + ax[1] * w * i + ay[1] * h * j, -1 + ax[2] * w * i + ay[2] * h * j];
      return [p[0] / -p[2], p[1] / -p[2]];
    });
  }
  // What the eye sees of a surface at (x, y): its extent on the plane [left, right, bottom, top].
  function visorSeen(x, y, w, h) {
    const c = visorCorners(x, y, w, h), xs = c.map(p => p[0]), ys = c.map(p => p[1]);
    return [Math.min(...xs), Math.max(...xs), Math.min(...ys), Math.max(...ys)];
  }
  // Moved until what the eye sees of it is inside the edges, on the one it is held by (`sx`: -1
  // left, 1 right; `sy`: -1 bottom, 1 top): the headset's fit().
  function visorOnEdge(lo, hi, s, low, high) {
    return s > 0 ? high - hi : s < 0 ? -low - lo : hi > high ? high - hi : lo < -low ? -low - lo : 0;
  }
  function visorFit(x, y, w, h, sx, sy, tans) {
    for (let k = 0; k < 6; ++k) {
      const [x0, x1, y0, y1] = visorSeen(x, y, w, h);
      const dx = visorOnEdge(x0, x1, sx, tans.side, tans.side), dy = visorOnEdge(y0, y1, sy, tans.bottom, tans.top);
      if (Math.abs(dx) < 1e-6 && Math.abs(dy) < 1e-6) break;
      x += dx; y += dy;
    }
    return [x, y];
  }
  // A free module's `at` (degrees) kept so it stays inside the edges for its size (w x h metres
  // at a metre). The Command Bar's `at` is its held edge: its top above the middle, else its bottom.
  function visorClampAt(item, w, h, x, y, edges) {
    const across = Math.max(0, edges.side - visorDeg(Math.atan(w / 2)));
    const hh = visorDeg(Math.atan(h / 2));
    const up = item === 'bar' ? edges.top : Math.max(0, edges.top - hh);
    const down = item === 'bar' ? edges.bottom : Math.max(0, edges.bottom - hh);
    return [Math.min(across, Math.max(-across, x)), Math.min(up, Math.max(-down, y))];
  }
  // A free module's centre on the plane for its `at`.
  function visorFreeCentre(item, w, h, at) {
    const y = visorTan(at[1]);
    return [visorTan(at[0]), item === 'bar' ? y + (at[1] >= 0 ? -h / 2 : h / 2) : y];
  }
  function visorBox(item, x, y, w, h, place) {
    const corners = visorCorners(x, y, w, h), xs = corners.map(c => c[0]), ys = corners.map(c => c[1]);
    const held = item === 'bar' ? y + (y >= 0 ? h / 2 : -h / 2) : y;
    return {item, x, y, w, h, place, corners, box:[Math.min(...xs), Math.max(...xs), Math.min(...ys), Math.max(...ys)],
      at:[visorDeg(Math.atan(x)), visorDeg(Math.atan(held))]};
  }
  // Where each module stands (or would, when shown), as the headset's layout(true).
  function visorMapLayout(visor) {
    const edges = {side:30, top:20, bottom:20, ...(visor.edges || {})}, items = visor.items || {};
    const tans = {side:visorTan(edges.side), top:visorTan(edges.top), bottom:visorTan(edges.bottom)};
    const on = item => items[item] && items[item].on !== false;
    const free = item => items[item]?.place === 'free';
    const size = item => item === 'bar' && Array.isArray(visor.bar_size) ? visor.bar_size : VISOR_SIZES[item];
    const freeBox = (item, w, h) => {
      const at = items[item].at || {x:0, y:0};
      const [x, y] = visorFit(...visorFreeCentre(item, w, h, visorClampAt(item, w, h, at.x, at.y, edges)), w, h, 0, 0, tans);
      return visorBox(item, x, y, w, h, 'free');
    };
    // The clock and battery ride in the Command Bar while it is on; cards only without it.
    const barOn = on('bar'), boxes = [];
    if (barOn) {
      const [w, h] = size('bar'), low = items.bar.place === 'bottom';
      const [x, y] = visorFit(0, low ? -visorInside(tans.bottom, h) : visorInside(tans.top, h), w, h, 0, low ? -1 : 1, tans);
      boxes.push(free('bar') ? freeBox('bar', w, h) : visorBox('bar', x, y, w, h, low ? 'bottom' : 'top'));
    }
    const parts = [['panel', on('panel')], ['clock', !barOn && on('clock')], ['battery', !barOn && on('battery')],
      ...VISOR_CARDS.map(card => [card, on(card)])];
    for (const [place] of VISOR_PLACES.filter(Boolean)) {
      const row = parts.filter(([item, shown]) => shown && !free(item) && items[item].place === place).map(([item]) => item);
      if (!row.length) continue;
      const gap = 0.015, total = row.reduce((sum, item) => sum + size(item)[0] + gap, -gap);
      const side = place.endsWith('right') ? 1 : place.endsWith('left') ? -1 : 0;
      let cursor = side * visorInside(tans.side, total) - total / 2;
      const sy = place.startsWith('top') ? 1 : place.startsWith('bottom') ? -1 : 0;
      const at = row.map(item => {
        const [w, h] = size(item), x = cursor + w / 2;
        cursor += w + gap;
        return [x, sy > 0 ? visorInside(tans.top, h) : sy < 0 ? -visorInside(tans.bottom, h) : 0];
      });
      // Then as the eye sees them: the row's outer end on the side edge, each card on its edge.
      for (let k = 0; k < 6; ++k) {
        // Side by side as seen, the gap between them (as seen at a metre) kept.
        for (let n = 1; n < row.length; ++n) {
          const left = visorSeen(...at[n - 1], ...size(row[n - 1]))[1], own = visorSeen(...at[n], ...size(row[n]))[0];
          at[n][0] += Math.tan(Math.atan(left) + Math.atan(gap)) - own;
        }
        let lo = Infinity, hi = -Infinity;
        row.forEach((item, n) => {
          const [x0, x1, y0, y1] = visorSeen(...at[n], ...size(item));
          lo = Math.min(lo, x0); hi = Math.max(hi, x1);
          at[n][1] += visorOnEdge(y0, y1, sy, tans.bottom, tans.top);
        });
        const dx = visorOnEdge(lo, hi, side, tans.side, tans.side);
        for (const a of at) a[0] += dx;
      }
      row.forEach((item, n) => boxes.push(visorBox(item, ...at[n], ...size(item), place)));
    }
    for (const [item, shown] of parts) if (shown && free(item)) boxes.push(freeBox(item, ...size(item)));
    return {edges, tans, boxes};
  }
  // A Look module's zone on the plane: its area grown by its zone's degrees, within the edges.
  function visorZone(box, zone, tans) {
    const grow = (at, degrees) => Math.tan(Math.max(-1.4, Math.min(1.4, Math.atan(at) + degrees * Math.PI / 180)));
    const z = {left:6, right:6, up:6, down:6, ...(zone || {})};
    const [x0, x1, y0, y1] = box.box;
    return [Math.max(-tans.side, grow(x0, -z.left)), Math.min(tans.side, grow(x1, z.right)),
            Math.max(-tans.bottom, grow(y0, -z.down)), Math.min(tans.top, grow(y1, z.up))];
  }
  // Where a module is now, as a free `at` (degrees, a tenth's precision): choosing Free keeps it there.
  function visorCurrentAt(visor, item) {
    const box = visorMapLayout(visor).boxes.find(b => b.item === item);
    const round = v => Math.round(v * 10) / 10 || 0;
    return box ? {x:round(box.at[0]), y:round(box.at[1])} : {x:0, y:0};
  }
  function renderVisorMap() {
    const visor = snapshot?.visor;
    if (!visor) { statusBanner('off', 'Visor unavailable', 'Update FrameWork on the Frame to use the Visor.'); return; }
    const {edges, tans, boxes} = visorMapLayout(visor), items = visor.items || {};
    // The map is the edges' frame and a little round it: the part of the view the Visor uses.
    const U = VISOR_UNIT, left = -(tans.side + VISOR_MARGIN) * U, top = -(tans.top + VISOR_MARGIN) * U;
    const width = 2 * (tans.side + VISOR_MARGIN) * U, height = (tans.top + tans.bottom + 2 * VISOR_MARGIN) * U;
    if (!visor.enabled) block(node('p', 'The Visor is off: this is where it would put things. Turn it on in its settings.', 'fw-muted'));
    if (visor.unlocked) block(node('p', 'Unlocked in the headset: every module and zone shows there, and the laser moves modules.', 'fw-muted'));
    const svg = svgNode('svg', {viewBox:`${left} ${top} ${width} ${height}`, class:'fw-visor-map', role:'img',
      'aria-label':`Map of the Visor: edges ${edges.side}° to the sides, ${edges.top}° up, ${edges.bottom}° down`});
    svg.dataset.fwTouchDrag = '';  // modules and zones are dragged on it
    if (!visor.enabled) svg.setAttribute('opacity', '0.55');
    const text = (x, y, value, attributes = {}) => {
      const t = svgNode('text', {x, y, 'font-size':6.5, fill:'var(--fw-text)', 'text-anchor':'middle',
        'dominant-baseline':'middle', ...attributes});
      t.textContent = value;
      return t;
    };
    const points = corners => corners.map(([x, y]) => `${(x * U).toFixed(2)},${(-y * U).toFixed(2)}`).join(' ');
    append(svg, svgNode('rect', {x:left, y:top, width, height, rx:10, fill:'var(--fw-surface-raised)'}));
    // Every 10 degrees from the middle, faintly, numbered along the top and left; the middle as a cross.
    const grid = {stroke:'var(--fw-border)', 'stroke-width':0.5, 'stroke-opacity':0.3};
    // (No number next to an edge: the edge has its own.)
    const clear = (v, ...edges) => edges.every(e => Math.abs(v - e) > 7);
    for (let a = -60; a <= 60; a += 10) {
      const x = visorTan(a) * U, y = -visorTan(a) * U;
      if (a && x > left + 6 && x < left + width - 6) {
        svg.appendChild(svgNode('line', {x1:x, y1:top, x2:x, y2:top + height, ...grid}));
        if (clear(x, -tans.side * U, tans.side * U, left + 10))
          svg.appendChild(text(x, top + 6, Math.abs(a) + '°', {'font-size':5.5, fill:'var(--fw-inactive)'}));
      }
      if (a && y > top + 6 && y < top + height - 6) {
        svg.appendChild(svgNode('line', {x1:left, y1:y, x2:left + width, y2:y, ...grid}));
        if (clear(y, -tans.top * U, tans.bottom * U, top + 6, 0))
          svg.appendChild(text(left + 7, y, Math.abs(a) + '°', {'font-size':5.5, fill:'var(--fw-inactive)'}));
      }
    }
    append(svg, svgNode('line', {x1:-3, y1:0, x2:3, y2:0, stroke:'var(--fw-inactive)', 'stroke-width':0.6}),
      svgNode('line', {x1:0, y1:-3, x2:0, y2:3, stroke:'var(--fw-inactive)', 'stroke-width':0.6}));
    // The edges: the frame the headset shows.
    append(svg, svgNode('rect', {x:-tans.side * U, y:-tans.top * U, width:2 * tans.side * U, height:(tans.top + tans.bottom) * U, rx:4,
      fill:'none', stroke:'var(--fw-accent)', 'stroke-width':0.9, 'stroke-dasharray':'6 4'}),
      text(tans.side * U + 2, 0, edges.side + '°', {'text-anchor':'start', fill:'var(--fw-accent)'}),
      text(-tans.side * U - 2, 0, edges.side + '°', {'text-anchor':'end', fill:'var(--fw-accent)'}),
      text(0, -tans.top * U - 5, edges.top + '°', {fill:'var(--fw-accent)'}),
      text(0, tans.bottom * U + 5.5, edges.bottom + '°', {fill:'var(--fw-accent)'}));
    // The plane under the pointer.
    const pointerAt = event => {
      const r = svg.getBoundingClientRect(), w = r.right - r.left, h = r.bottom - r.top;
      if (!(w > 0 && h > 0)) return null;
      return [(left + (event.clientX - r.left) / w * width) / U, -(top + (event.clientY - r.top) / h * height) / U];
    };
    const start = (event, drag) => {
      const at = pointerAt(event);
      if (event.button !== 0 || !at || visorDrag) return;
      visorDrag = {...drag, id:event.pointerId, x:event.clientX, y:event.clientY, moved:false, from:at};
      svg.setPointerCapture?.(event.pointerId);
      event.stopPropagation?.();
    };
    const names = Object.fromEntries(VISOR_ITEMS.map(([item, label]) => [item, label]));
    // The Look modules' zones, with a handle on each side to drag.
    const zoneSides = {left:[0, 'x'], right:[1, 'x'], down:[2, 'y'], up:[3, 'y']};
    const drawZone = (rect, zone, handles) => {
      const [x0, x1, y0, y1] = zone;
      rect.setAttribute('x', x0 * U); rect.setAttribute('y', -y1 * U);
      rect.setAttribute('width', (x1 - x0) * U); rect.setAttribute('height', (y1 - y0) * U);
      for (const [side, handle] of Object.entries(handles)) {
        const vertical = zoneSides[side][1] === 'x', at = zone[zoneSides[side][0]] * U;
        handle.setAttribute('x', vertical ? at - 3 : x0 * U); handle.setAttribute('y', vertical ? -y1 * U : -at - 3);
        handle.setAttribute('width', vertical ? 6 : (x1 - x0) * U); handle.setAttribute('height', vertical ? (y1 - y0) * U : 6);
      }
    };
    for (const box of boxes.filter(b => items[b.item]?.show === 'look')) {
      const current = items[box.item], zone = visorZone(box, current.zone, tans);
      const rect = svgNode('rect', {fill:'var(--fw-accent)', 'fill-opacity':0.14, stroke:'var(--fw-text)',
        'stroke-opacity':0.75, 'stroke-width':0.9, 'stroke-dasharray':'2.5 2'});
      rect.dataset.fwVisorZone = box.item;
      svg.appendChild(rect);
      const handles = {};
      for (const side of Object.keys(zoneSides)) {
        const handle = svgNode('rect', {fill:'transparent'});
        handle.dataset.fwZoneHandle = box.item + ':' + side;
        handle.style.cursor = zoneSides[side][1] === 'x' ? 'ew-resize' : 'ns-resize';
        handle.addEventListener('pointerdown', event => start(event, {kind:'zone', item:box.item, side, box, rect, handles,
          zone:{left:6, right:6, up:6, down:6, ...(current.zone || {})}}));
        handles[side] = handle;
      }
      drawZone(rect, zone, handles);
      append(svg, ...Object.values(handles));
    }
    for (const box of boxes) {
      const current = items[box.item] || {}, show = current.show || 'always';
      const shape = svgNode('polygon', {points:points(box.corners), fill:'var(--fw-accent-soft)',
        'fill-opacity':Math.max(0.25, (current.opacity ?? 100) / 100), stroke:'var(--fw-accent)', 'stroke-width':0.7,
        'stroke-linejoin':'round'});
      if (show !== 'always') shape.setAttribute('stroke-dasharray', show === 'look' ? '1.2 1.2' : '3.5 2');
      shape.dataset.fwVisorItem = box.item;
      shape.style.cursor = 'grab';
      shape.addEventListener('pointerdown', event => start(event, {kind:'module', item:box.item, box, shape}));
      svg.appendChild(shape);
      if (box.item === 'panel') {
        // It opens from its button as set (expand), as the headset places it: Auto is toward the
        // middle across, and up when the button is below the middle of the view.
        // Moved on its own (open_at), it opens from that corner instead, the same way.
        const expand = current.expand || {}, moved = current.open_at;
        const ax = moved ? visorTan(moved.x) : box.x, ay = moved ? visorTan(moved.y) : box.y;
        const dir = expand.x === 'left' ? -1 : expand.x === 'right' ? 1 : ax >= 0 ? -1 : 1;
        const up = expand.y === 'up' || (expand.y !== 'down' && ay < -0.02);
        const from = moved ? ax * U : (dir > 0 ? box.box[1] : box.box[0]) * U + dir * 4, y = -ay * U, to = y + (up ? -8 : 8);
        const arrow = svgNode('polyline', {points:`${from},${y} ${from + dir * 12},${y} ${from + dir * 12},${to}`, fill:'none',
          stroke:'var(--fw-accent)', 'stroke-width':0.6, 'stroke-dasharray':'2 1.5'});
        arrow.dataset.fwVisorOpens = (dir > 0 ? 'right' : 'left') + ' ' + (up ? 'up' : 'down') + (moved ? ' moved' : '');
        if (moved) append(svg, svgNode('circle', {cx:from, cy:y, r:1.6, fill:'var(--fw-accent)'}));
        append(svg, arrow, text(from + dir * 14, y + (up ? 1.6 : 0), (moved ? 'Panel ' : 'opens ') + (up ? '↑' : '↓'),
          {'font-size':4.5, fill:'var(--fw-inactive)', 'text-anchor':dir > 0 ? 'start' : 'end'}));
      }
    }
    // Dragging: a module follows the pointer (kept inside the edges) and is placed freely where it
    // is let go; a zone's side follows it, 0 to 30 degrees out from its module.
    const angle = v => visorDeg(Math.atan(v));
    const update = (drag, at) => {
      const {box} = drag;
      if (drag.kind === 'module') {
        const to = [box.at[0] + angle(at[0]) - angle(drag.from[0]), box.at[1] + angle(at[1]) - angle(drag.from[1])];
        drag.to = visorClampAt(drag.item, box.w, box.h, to[0], to[1], edges);
        const [x, y] = visorFit(...visorFreeCentre(drag.item, box.w, box.h, drag.to), box.w, box.h, 0, 0, tans);
        drag.shape.setAttribute('points', points(visorCorners(x, y, box.w, box.h)));
        return;
      }
      const [x0, x1, y0, y1] = box.box;
      const reach = {left:angle(x0) - angle(at[0]), right:angle(at[0]) - angle(x1),
        down:angle(y0) - angle(at[1]), up:angle(at[1]) - angle(y1)}[drag.side];
      drag.value = Math.round(Math.min(VISOR_ZONE_LIMIT, Math.max(0, reach)));
      drawZone(drag.rect, visorZone(box, {...drag.zone, [drag.side]:drag.value}, tans), drag.handles);
    };
    svg.addEventListener('pointermove', event => {
      const drag = visorDrag;
      if (!drag || event.pointerId !== drag.id) return;
      if (!drag.moved) {
        if (Math.hypot(event.clientX - drag.x, event.clientY - drag.y) < 4) return;
        drag.moved = true; holdRender();
      }
      const at = pointerAt(event);
      if (at) update(drag, at);
    });
    const finish = (event, cancel) => {
      const drag = visorDrag;
      if (!drag || (event.pointerId != null && event.pointerId !== drag.id)) return;
      visorDrag = null;
      svg.releasePointerCapture?.(drag.id);
      if (drag.moved && !cancel) {
        const round = v => Math.round(v * 10) / 10 || 0;
        if (drag.kind === 'module' && drag.to)
          setVisor({items:{[drag.item]:{place:'free', at:{x:round(drag.to[0]), y:round(drag.to[1])}}}});
        else if (drag.kind === 'zone' && drag.value != null && drag.value !== drag.zone[drag.side])
          setVisor({items:{[drag.item]:{zone:{[drag.side]:drag.value}}}});
      }
      if (drag.moved) { if (cancel) renderPending = true; releaseRender(); }
    };
    svg.addEventListener('pointerup', event => finish(event, false));
    svg.addEventListener('pointercancel', event => finish(event, true));
    svg.addEventListener('lostpointercapture', event => finish(event, true));
    // One label a place, under the row (over it at the bottom); free modules each have their own.
    const labelKey = box => box.place === 'free' ? 'free:' + box.item : box.place;
    for (const key of new Set(boxes.map(labelKey))) {
      const row = boxes.filter(box => labelKey(box) === key), place = row[0].place;
      const below = place === 'free' ? row[0].y >= 0 || row[0].box[2] > -tans.bottom + 0.15 : !place.startsWith('bottom');
      const left = Math.min(...row.map(b => b.box[0])) * U, right = Math.max(...row.map(b => b.box[1])) * U;
      const y = below ? -Math.min(...row.map(b => b.box[2])) * U + 5 : -Math.max(...row.map(b => b.box[3])) * U - 5;
      const [x, anchor] = place.endsWith('right') ? [right, 'end'] : place.endsWith('left') ? [left, 'start'] : [(left + right) / 2, 'middle'];
      svg.appendChild(text(x, y, row.map(box => names[box.item]).join(' · '), {'font-size':5.5, 'text-anchor':anchor}));
    }
    block(svg);
    block(node('p', 'As the headset shows it. Drag a module to place it freely; drag the side of a shaded look zone to ' +
      'change how far it reaches. Outlines: solid, always shown; dashed, while interacting; dotted, on a look. ' +
      'The dashed frame is the edges.', 'fw-muted'));
    group('In View', () => {
      for (const [item, label] of VISOR_ITEMS) {
        const current = items[item] || {};
        const place = current.place === 'free' ? `Free (${visorDegrees(current.at?.x)}°, ${visorDegrees(current.at?.y)}°)` :
          VISOR_PLACES.find(p => p?.[0] === current.place)?.[2] || current.place;
        const zone = current.zone || {}, sides = ['left', 'right', 'up', 'down'].map(s => zone[s] ?? 6);
        const look = current.show === 'look' ? ' · zone ' + (new Set(sides).size === 1 ? sides[0] + '°' : sides.map(v => v + '°').join('/')) : '';
        const where = current.on === false ? 'Off' : (item === 'clock' || item === 'battery') && items.bar?.on !== false ?
          'In the Command Bar' : place + ' · ' + (VISOR_SHOW_NAMES[current.show] || 'Always') + look + ' · ' + (current.opacity ?? 100) + '%';
        setting(label, node('span', where, 'fw-muted'));
      }
    });
    group('How It Behaves', () => {
      const chord = visor.chord || {buttons:[], hold_ms:2000}, hold = (chord.hold_ms ?? 2000) / 1000;
      setting('Visor', node('span', visor.enabled ? (visor.unlocked ? 'On · unlocked' : 'On') : 'Off', 'fw-muted'));
      setting('Follow', node('span', (visor.follow === 'soft' ? 'Soft' : 'Hard') + ' · ' + Number(visor.distance ?? 1).toFixed(1) + ' m', 'fw-muted'));
      setting('Interaction', node('span', visor.armed ? 'On now' : 'Off now', 'fw-muted'),
        (chord.buttons || []).map(visorButtonName).join(' + ') + (hold ? ', held ' + hold.toFixed(1) + ' s' : ', instant') +
        (visor.idle_seconds ? '; off after ' + visor.idle_seconds + ' s unused' : ''));
      const looks = VISOR_ITEMS.some(([item]) => items[item]?.on !== false && items[item]?.show === 'look');
      setting('Eye Tracking', node('span', !looks ? 'Not used' : {tracking:'Working', waiting:'Waiting',
        unavailable:'Not available', off:'Starting'}[visor.gaze] || 'Waiting', visor.gaze === 'unavailable' && looks ? 'fw-error' : 'fw-muted'),
        looks ? 'Look for ' + ((visor.look?.dwell_ms ?? 300) / 1000).toFixed(1) + ' s, stays ' + ((visor.look?.linger_ms ?? 1500) / 1000).toFixed(1) + ' s; ' +
          (visor.look?.calibration ? 'calibrated' : 'not calibrated') : '');
    });
  }
  // Settings → Updates (in the headset): FrameWork updating itself from GitHub, with no PC needed
  // (framework/frame_updates.py). Its steps run on the Frame; this asks how they are going every two
  // seconds while one runs. Installing restarts FrameWork when it has finished, so it asks first.
  let frameUpdates = null, frameUpdatesBusy = false, frameUpdatesConfirm = false, frameUpdatesPoll = 0, frameNotesOpen = false;
  async function frameUpdateAction(name, arg = {}, quiet = false) {
    if (!quiet) { frameUpdatesBusy = true; render(); }
    const reply = await call(name, arg, 20000);
    frameUpdatesBusy = false;
    if (reply.ok) frameUpdates = reply.value;
    else if (name === 'frame_update_status' && !frameUpdates) frameUpdates = {unavailable:true};
    else if (!quiet) setError(reply.error || 'The update step failed');
    render(); watchFrameUpdates();
  }
  function watchFrameUpdates() {
    clearTimeout(frameUpdatesPoll);
    const u = frameUpdates, last = u?.last_install?.state;
    // While a step runs, and while FrameWork restarts after an install (the Frame stops answering then).
    if (!stopped && u && !u.unavailable && (u.busy || last === 'running' || last === 'installed_pending'))
      frameUpdatesPoll = setTimeout(() => { if (visible && page === 'manage') frameUpdateAction('frame_update_status', {}, true); else watchFrameUpdates(); }, 2000);
  }
  function renderFrameUpdates() {
    if (!frameUpdates && !frameUpdatesBusy) { frameUpdateAction('frame_update_status', {}, true); }
    const u = frameUpdates;
    if (!u) { statusBanner('off', 'Reading update settings…'); return; }
    if (u.unavailable) { statusBanner('off', 'Updates unavailable', 'This FrameWork on the Frame cannot update itself yet; update it from the PC app.'); return; }
    const busy = frameUpdatesBusy || !!u.busy, check = u.check || {}, last = u.last_install;
    if (last?.state === 'running' || last?.state === 'installed_pending')
      statusBanner('on', 'Installing FrameWork ' + last.tag.replace(/^v/, ''), 'FrameWork restarts when it has finished; the Panel closes and comes back. SteamVR keeps running.');
    else if (last?.state === 'failed')
      statusBanner('off', 'FrameWork ' + last.tag.replace(/^v/, '') + ' was not installed', (last.log || '').trim().split('\n').slice(-3).join(' '));
    group('FrameWork', () => {
      setting('Installed', node('span', u.version, 'fw-set-value'),
        last?.state === 'installed' ? 'Updated from ' + (last.from || 'an earlier version') + '.' : 'The version running on this Frame.');
      setting('Update Channel', segmented('Update channel', [['stable', 'Stable'], ['beta', 'Beta']], u.channel,
        channel => frameUpdateAction('frame_update_channel', {channel}), busy),
        'Stable: finished releases. Beta: also beta releases, which come first and may be unfinished.');
    });
    group('Updates', () => {
      const latest = check.latest ? check.latest.replace(/^v/, '') : '';
      const said = u.busy === 'checking' ? 'Checking GitHub…' : u.busy === 'downloading' ? (u.step || 'Downloading…') :
        u.busy === 'installing' ? 'Starting the install…' : u.error ? u.error :
        check.state === 'done' ? (check.available ? 'FrameWork ' + latest + ' is available.' : latest ? 'Up to date: ' + latest +
          ' is the newest on this channel.' : 'No releases on this channel yet.') :
        'Checks GitHub for a newer FrameWork. The PC app is not needed.';
      setting('Status', null, said);
      const buttons = [action(u.busy === 'checking' ? 'Checking…' : 'Check for Updates', () => frameUpdateAction('frame_update_check'),
        check.available && !u.prepared ? '' : 'fw-primary', busy)];
      if (check.available && !u.prepared)
        buttons.push(action(u.busy === 'downloading' ? 'Downloading…' : 'Download ' + latest, () => frameUpdateAction('frame_update_download'), 'fw-primary', busy));
      if (u.prepared && !frameUpdatesConfirm)
        buttons.push(action('Restart FrameWork', () => { frameUpdatesConfirm = true; render(); }, 'fw-primary', busy));
      actions(...buttons);
      if (u.prepared && frameUpdatesConfirm) {
        block(node('p', 'FrameWork ' + u.prepared.replace(/^v/, '') + ' is downloaded and checked. Installing takes about a minute; ' +
          'then FrameWork restarts, so the Panel closes and comes back. SteamVR and your game keep running.', 'fw-muted'));
        actions(action('Install and Restart', () => { frameUpdatesConfirm = false; frameUpdateAction('frame_update_install', {confirm:true}); }, 'fw-primary', busy),
          action('Cancel', () => { frameUpdatesConfirm = false; render(); }));
      }
      if (check.available && check.notes) {
        const toggle = action((frameNotesOpen ? 'Hide' : 'Show') + ' ▾', () => { frameNotesOpen = !frameNotesOpen; render(); }, 'fw-swatch-button');
        toggle.setAttribute('aria-label', "What's New"); toggle.setAttribute('aria-expanded', String(frameNotesOpen));
        setting("What's New", toggle, 'What changed since ' + u.version + '.');
        if (frameNotesOpen) block(node('pre', check.notes.replace(/^#+ /gm, ''), 'fw-notes'));
      }
    });
    group('GitHub Access', () => {
      if (u.key) {
        setting('Update Key', null, 'GitHub lets the Frame read FrameWork’s releases with this key once it is added, read-only, to ' +
          u.deploy_keys_page + ' (Add deploy key). The PC app’s Updates tab can copy it.');
        block(node('p', u.key, 'fw-code'));
      } else {
        setting('Update Key', action('Make Update Key', () => frameUpdateAction('frame_update_key'), check.needs_key ? 'fw-primary' : '', busy),
          'Needed while FrameWork’s repository is private: a read-only key that lets this Frame download releases from GitHub.');
      }
    }, check.access === 'key' ? 'Using the update key' : check.access === 'public' ? 'Public' : '');
  }
  function renderSettings() {
    if(!snapshot?.config){statusBanner('off','Waiting for Frame settings','The controls will appear when the Frame responds.');return;}
    if(snapshot.recovered)block(node('p','Configuration recovered. Review saved content before making changes.','fw-error'));
    const panelHost=panelControls(),wristHost=panelHost?.wristSettings&&typeof panelHost.wrist==='function';
    // The PC app's Settings tab: Panel, Command Bar and Bracer settings sit beside their VR preview under Frame
    // Controls there, and folders, backups and the capture service under Settings → PC Companion.
    const pcSettings=desktopControls&&!desktopPanelSetup;
    // General is one pane: the interface, streaming and eye tracking, the modules, monitors, storage, backups
    // and About (once General and System). The PC app shows only it, with no tabs.
    const tab=desktopPanelSetup||(pcSettings?'general':subnav('manage','Settings sections',[
      ['general','General'],['panel','Panel'],['bar','Command Bar'],['bracers','Bracers'],['visor','Visor'],['updates','Updates']]));
    if(pcSettings)block(node('p','Settings for the Panel, Command Bar, Bracers and Visor are in Systems, beside their VR preview. Folders, '+
      'backups and the PC capture service are in Settings → PC Companion, and updates in the Updates tab.','fw-muted'));
    if(tab==='general'){
      group('Interface',()=>{
        switchSetting('Interface Sounds',dock().sound_enabled!==false,async enabled=>{
          const result=await request('set_sounds',{enabled});if(result&&enabled)playSound('tab');
        },{aria:'Interface sounds',hint:'Play feedback for FrameWork buttons and menus.'});
      });
      renderVrSettings();
    }else if(tab==='panel'){
      // One pane, like the Command Bar's and the Bracers': how the panel looks, how it docks, its apps.
      group('Panel Appearance', () => {
        setting('Icon Size', sizeControl('icons', dock().icon_size || 'medium', size => request('set_icon_size', {size}),
          'fwIconSize'), '', {group:'Icon Size'});
        if (panelHost) {
          // The panel's text magnification (kept by the native panel with its size and position).
          const native = panelHost;
          const level = typeof native.zoomLevel === 'number' ? native.zoomLevel : 0;
          const current = Object.entries(TEXT_SIZES).find(([, value]) => Math.abs(value - level) < 0.02)?.[0] || '';
          setting('Text Size', sizeControl('text', current, size => {
            if (native.zoomTo) native.zoomTo(TEXT_SIZES[size]);
            else if (level > 0) native.zoom?.(TEXT_SIZES[size] / level);
          }, 'fwTextSize'), '', {group:'Text Size'});
        }
        switchSetting('Hide Over PC Tabs', dock().hide_over_pc_tabs !== false,
          enabled => request('set_hide_over_pc_tabs', {enabled}), {aria:'Hide over the PC tabs',
            hint:'While streaming, the Panel and Command Bar step aside on the PC’s Desktop, Library and Settings ' +
              'tabs, where docking can’t attach. The FrameWork button brings them back.'});
        block(node('p', 'Unlock the Panel layout using its padlock to drag module buttons into order. Settings stays at the end.',
          'fw-muted'));
      });
      group('Docking', () => {
        // Space between the active window and the docked panel.
        gapSetting('dock_gap', 'Panel Gap');
        if (panelHost) actions(action('Reset Panel', () => panelHost.reset()));
        block(node('p', panelHost?.remote ? 'These change the panel in the headset; dock it there by dropping it beside ' +
          'the window.' : "Dock by dropping the panel beside the window's left or right edge. The Command Bar's " +
          'docking is in its own settings.', 'fw-muted'));
      });
      group('Apps', () => {
        switchSetting('Hide Original Icons', !!dock().hide_grouped_icons, enabled => request('set_consolidation', {enabled}),
          {aria:'Hide assigned original icons', hint:'For apps assigned to the panel or a folder.'});
        const ignored = dock().ignored_apps || [];
        const toggle = action(null, () => { ignoredOpen = !ignoredOpen; render(); }, 'fw-swatch-button');
        toggle.setAttribute('aria-label', 'Ignored Apps');
        toggle.setAttribute('aria-expanded', String(ignoredOpen));
        toggle.appendChild(node('span', (ignoredOpen ? 'Hide' : 'Show') + ' ▾'));
        setting(`Ignored Apps (${ignored.length})`, toggle, 'Apps left out of Add.');
        if (ignoredOpen) {
          const body = block();
          if (!ignored.length) body.appendChild(node('p', 'No ignored apps.', 'fw-muted'));
          for (const item of ignored) {
            const restore = action('Restore', async () => { await request('restore_app', {key:item.key}); }, 'fw-restore');
            restore.setAttribute('aria-label', 'Restore ' + item.label);
            body.appendChild(append(node('div', null, 'fw-ignored-row'), node('span', item.label), restore));
          }
        }
      });
    }else if(tab==='bar'){
      renderBarSettings(panelHost);
    }else if(tab==='visor'){
      renderVisorSettings();
    }else if(tab==='bracers'){
      if(wristHost)wristSettings(panelHost);
      else statusBanner('off','Bracer controls unavailable','Connect the Frame’s native panel to configure its bracers.');
    }else if(tab==='updates'){
      renderFrameUpdates();
    }
    if(tab==='general'){
      group('Modules', () => switchGrid([
        ['dock_folders', 'Apps', appsEnabled()], ['cooling', 'Cooling', coolingEnabled()],
        ['diagnostics', 'Diagnostics', diagnosticsEnabled()], ['devices', 'Devices', devicesEnabled()],
        ['controls', 'Controls', controlsEnabled()],
        ['customization', 'Customization', customizationEnabled()], ['tweaks', 'Tweaks', tweaksEnabled()],
      ].map(([id, label, enabled]) => [label, enabled, on => request('set_module_enabled', {module_id:id, enabled:on}),
        {aria:`Enable ${label} module`}])));
      if(!pcSettings&&!monitorService&&!monitorServiceBusy)refreshMonitorService();
      group('Monitors', () => {
        switchSetting('Frame Integration', screensEnabled(), enabled =>
          request('set_module_enabled', {module_id:'screens', enabled}),
          {aria:'Enable Monitors module', hint:'Monitor docking, controller input and tracking on the Frame. Turn this and '+
            'the PC Capture Service off to disable Monitors completely.'});
        if (pcSettings) return;  // the PC's own switch is in Settings → PC Companion → Monitors
        if (typeof monitorService?.enabled === 'boolean') {
          switchSetting('PC Capture Service', monitorService.enabled, setMonitorService,
            {disabled:monitorServiceBusy, hint:monitorService.note || ''});
        } else {
          setting('PC Capture Service', action(monitorServiceBusy ? 'Checking…' : 'Check PC', refreshMonitorService, '', monitorServiceBusy),
            monitorService?.error || 'Connect the paired PC to change its monitor capture service.');
        }
        block(node('p', 'With PC capture disabled, monitors stop rendering and capturing. Quit SteamVR normally to release all monitor resources; they stay off next session. Other FrameWork modules keep running.', 'fw-muted'));
      });
      if(!pcSettings){
      group('Storage', () => {
        if (customizationEnabled()) {
          const root = field('Root directory', contentRoot(), 'frame-content-root');
          root.maxLength = 480; root.setAttribute('aria-label', 'Root directory');
          const save = saveButton('Save root directory', () => request('set_content_folders', {frame_root: root.value.trim().replace(/\/+$/, ''),
            pc_transfer_folder: snapshot.config.modules.customization?.pc_transfer_folder || '~/Documents/FrameWork/Transfer'}));
          setting('Root Folder', null, 'Transfer, Logs, Boot_Videos, Splash_Images and Screenshots are kept inside it.');
          block(fieldRow(root, save));
        }
      });
      group('Backup', () => {
        if (!backupStatus && !backupBusy) backupAction('backup_status');
        setting('Configuration Backups', node('span', backupStatus?.count ? String(backupStatus.count) : '', 'fw-set-value'),
          backupNote || (backupStatus?.unavailable ? 'Backup needs FrameWork 1.0.22 or newer on the Frame.' :
          backupStatus ? (backupStatus.count ? `Latest: ${backupStatus.latest} in ${backupStatus.folder}` :
          `Backups are saved in ${backupStatus.folder}`) : 'Checking backups…'));
        const restore = action(backupConfirm ? 'Confirm Restore' : 'Restore Latest Backup', () => {
          if (!backupConfirm) { backupConfirm = true; render(); return; }
          backupAction('backup_restore', {confirm:true});
        }, backupConfirm ? 'fw-danger' : '', backupBusy || !backupStatus?.count);
        actions(action('Back Up Configuration', () => backupAction('backup_save'), 'fw-primary', backupBusy),
          restore, backupConfirm ? action('Cancel', () => { backupConfirm = false; render(); }) : null);
      });
      }
      group('About', () => {
        const about = append(node('div', null, 'fw-about'), append(node('span', null, 'fw-set-text'),
          node('span', 'FrameWork ' + (snapshot.version || ''), 'fw-set-label'),
          node('span', window.FrameWorkDesktop ? 'Showing the Frame’s settings from this PC' : 'Running on this Frame', 'fw-set-hint')));
        about.appendChild(action(window.FrameWorkDesktop ? 'Exit on Frame' : 'Exit FrameWork',
          () => { exitConfirm = true; render(); }, 'fw-danger'));
        content.appendChild(about);
      });
    }
    if (exitConfirm) {
      const backdrop = node('div', null, 'fw-confirm-backdrop');
      const confirm = node('div', null, 'fw-confirm');
      confirm.setAttribute('role', 'alertdialog'); confirm.setAttribute('aria-label', 'Exit FrameWork?');
      append(confirm, node('p', window.FrameWorkDesktop ?
        'Close FrameWork on the Frame until the next login or manual start? The PC companion stays open.' :
        'Close FrameWork until the next login or manual start?'),
        line(action('Cancel', () => { exitConfirm = false; render(); }),
          action('Exit', async () => { await request('exit_framework'); }, 'fw-danger')));
      showDialog(append(backdrop, confirm));
    }
  }
