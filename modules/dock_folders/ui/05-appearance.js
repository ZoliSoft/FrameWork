  // Room View tint and Chaperone boundary: SteamVR's own settings, read from the running SteamVR.
  let appearance = null, appearanceLoading = false;
  async function refreshAppearance() {
    if (appearanceLoading) return;
    appearanceLoading = true;
    const reply = await call('appearance_status');
    appearanceLoading = false;
    const previous = appearance;
    appearance = reply.ok ? reply.value : {values:null, reason:reply.error || 'SteamVR settings are unavailable'};
    // (Customization shows these, and Monitors its passthrough switch.)
    if (visible && (page === 'screens' || page === 'customization' && pageTabs.customization === 'room') &&
        JSON.stringify(previous) !== JSON.stringify(appearance)) renderSoon();
  }
  async function setAppearance(changes) {
    const reply = await call('set_appearance', {changes});
    if (!reply.ok) { setError(reply.error || 'SteamVR refused the setting'); refreshAppearance(); return; }
    error = ''; appearance = reply.value; render();
  }
  function hsvToRgb(h, s, v) {
    const f = n => { const k = (n + h / 60) % 6; return Math.round(255 * (v - v * s * Math.max(0, Math.min(k, 4 - k, 1)))); };
    return [f(5), f(3), f(1)];
  }
  function rgbToHsv(r, g, b) {
    r /= 255; g /= 255; b /= 255;
    const max = Math.max(r, g, b), delta = max - Math.min(r, g, b);
    let h = 0;
    if (delta) h = max === r ? ((g - b) / delta) % 6 : max === g ? (b - r) / delta + 2 : (r - g) / delta + 4;
    return [(h * 60 + 360) % 360, max ? delta / max : 0, max];
  }
  const rgbCss = rgb => `rgb(${rgb[0]},${rgb[1]},${rgb[2]})`;
  // A colour picker: quick swatches, a saturation/brightness field and a hue strip. `hueOnly`
  // leaves out the field (Room View takes a hue and nothing else). `commit(h, s, v)` runs when
  // a swatch is tapped or a drag ends.
  function colorPicker(label, [hue, sat, val], hueOnly, commit) {
    const state = {h:hue, s:hueOnly ? 1 : sat, v:hueOnly ? 1 : val};
    const wrap = node('div', null, 'fw-pick');
    wrap.setAttribute('role', 'group'); wrap.setAttribute('aria-label', label);
    const sample = node('span', null, 'fw-hue-sample');
    wrap.appendChild(append(node('div', null, 'fw-pick-head'), node('span', label), sample));
    const swatches = node('div', null, 'fw-pick-swatches');
    const presets = Array.from({length:12}, (_, index) => [index * 30, 1, 1]);
    if (!hueOnly) presets.push([0, 0, 1]);
    for (const [h, s, v] of presets) {
      const pick = action(null, () => commit(h, s, v), 'fw-pick-swatch');
      pick.style.backgroundColor = rgbCss(hsvToRgb(h, s, v));
      pick.setAttribute('aria-label', `${label}: ${s ? 'hue ' + h + '°' : 'white'}`);
      swatches.appendChild(pick);
    }
    wrap.appendChild(swatches);
    const field = hueOnly ? null : node('div', null, 'fw-pick-field');
    const fieldKnob = field ? field.appendChild(node('span', null, 'fw-pick-knob')) : null;
    const strip = node('div', null, 'fw-pick-hue'), stripKnob = strip.appendChild(node('span', null, 'fw-pick-knob'));
    const paint = () => {
      sample.style.backgroundColor = rgbCss(hsvToRgb(state.h, state.s, state.v));
      stripKnob.style.left = (state.h / 360 * 100) + '%';
      if (field) {
        field.style.background = `linear-gradient(to top,#000,transparent),linear-gradient(to right,#fff,transparent),${rgbCss(hsvToRgb(state.h, 1, 1))}`;
        fieldKnob.style.left = (state.s * 100) + '%'; fieldKnob.style.top = ((1 - state.v) * 100) + '%';
      }
    };
    // Dragging follows the pointer; the setting is written once, when the trigger is released.
    const drag = (element, apply) => {
      const move = event => {
        const box = element.getBoundingClientRect();
        apply(Math.max(0, Math.min(1, (event.clientX - box.left) / Math.max(1, box.width))),
              Math.max(0, Math.min(1, (event.clientY - box.top) / Math.max(1, box.height))));
        paint();
      };
      element.dataset.fwTouchDrag = '';  // a touch on the Bracer drags it (not scrolls)
      element.addEventListener('pointerdown', event => {
        if (event.button > 0) return;
        event.preventDefault(); holdRender(); move(event);
        try { element.setPointerCapture?.(event.pointerId); } catch (_) {}
        const finish = () => {
          element.removeEventListener('pointermove', move);
          document.removeEventListener('pointerup', finish); document.removeEventListener('pointercancel', finish);
          commit(state.h, state.s, state.v);
        };
        element.addEventListener('pointermove', move);
        document.addEventListener('pointerup', finish); document.addEventListener('pointercancel', finish);
      });
    };
    if (field) { drag(field, (px, py) => { state.s = px; state.v = 1 - py; }); wrap.appendChild(field); }
    drag(strip, px => { state.h = Math.min(359.9, px * 360); });
    wrap.appendChild(strip);
    paint();
    return wrap;
  }
  // Passthrough tint and the Chaperone boundary: SteamVR's own settings. A colour shows as a
  // swatch; its picker opens under the row when the swatch is tapped.
  let colorOpen = '';
  function colorSetting(key, label, rgb, picker, locked = false, hint = '') {
    const open = colorOpen === key;
    const sample = node('span', null, 'fw-hue-sample'); sample.style.backgroundColor = rgbCss(rgb);
    const toggle = action(null, () => { colorOpen = open ? '' : key; render(); }, 'fw-swatch-button', locked);
    append(toggle, sample, node('span', open ? 'Done' : 'Change'));
    toggle.setAttribute('aria-expanded', String(open));
    toggle.setAttribute('aria-label', (open ? 'Close ' : 'Change ') + label);
    setting(label, toggle, hint);
    if (open) content.appendChild(picker());
  }
  function renderAppearance() {
    const v = appearance?.values;
    if (!v) {
      statusBanner(appearance ? 'warn' : 'off', appearance ? 'SteamVR settings are unavailable' : 'Reading SteamVR settings…',
        appearance?.reason && appearance.reason !== 'SteamVR settings are unavailable' ? appearance.reason : '');
      return;
    }
    group('Passthrough', () => {
      // The theme in use can set the tint (its Passthrough colour), or the tint is picked here.
      const matchTheme = snapshot.config.modules.customization?.passthrough_theme === true;
      const theme = (snapshot.themes || []).find(item => item.id === currentTheme());
      switchSetting('Match Tint to Theme', matchTheme, async enabled => {
        if (await request('set_theme_tint', {enabled})) refreshAppearance();
      }, {aria:'Match passthrough tint to theme', hint:matchTheme && theme ?
        `${theme.name} sets the tint. Change themes and it follows.` : 'Let the theme you use set the tint.'});
      if (matchTheme) {
        const sample = node('span', null, 'fw-hue-sample');
        sample.style.backgroundColor = theme?.colors?.passthrough || THEME_DEFAULTS.passthrough;
        const edit = action(null, () => openThemeEditor(theme?.id, 'passthrough'), 'fw-swatch-button', !theme);
        append(edit, sample, node('span', 'Edit Theme'));
        edit.setAttribute('aria-label', `Edit the ${theme?.name || ''} theme's passthrough color`);
        setting('Passthrough Color', edit, 'Set by the theme.');
        return;
      }
      const hue = Math.min(359.9, v.passthrough_hue * 360);
      colorSetting('passthrough', 'Passthrough Color', hsvToRgb(hue, 1, 1), () => colorPicker('Passthrough Color',
        [hue, 1, 1], true, next => setAppearance({passthrough_hue:Math.round(next / 360 * 1000) / 1000})), false,
        v.passthrough_auto_tint ? 'SteamVR is matching it to content; a color replaces that.' : '');
    });
    group('Boundary', () => {
      setting('Style', segmented('Chaperone boundary style', [[0, 'Beginner'], [1, 'Intermediate'], [2, 'Squares'],
        [3, 'Advanced'], [4, 'Developer']], v.chaperone_style, style => setAppearance({chaperone_style:style}), false, true),
        'From a full grid (Beginner) to the floor outline alone (Developer).', {stack:true});
      const rgb = [v.chaperone_red, v.chaperone_green, v.chaperone_blue];
      colorSetting('boundary', 'Boundary Color', rgb, () => colorPicker('Boundary Color', rgbToHsv(...rgb), false,
        (h, s, value) => {
          const [red, green, blue] = hsvToRgb(h, s, value);
          setAppearance({chaperone_red:red, chaperone_green:green, chaperone_blue:blue});
        }));
      setting('Opacity', slideControl('Opacity', 30, 255, 1, v.chaperone_opacity, value => Math.round(value / 2.55) + '%',
        opacity => setAppearance({chaperone_opacity:Math.round(opacity)})), '', {cls:'fw-slide-row'});
      setting('Activation Distance', slideControl('Activation Distance', 0.2, 2, 0.05, v.chaperone_distance,
        value => value.toFixed(2) + ' m', distance => setAppearance({chaperone_distance:distance})),
        'How close you come before it shows.', {cls:'fw-slide-row'});
      setting('Wall Height', slideControl('Wall Height', 1, 4, 0.1, v.chaperone_height, value => value.toFixed(1) + ' m',
        height => setAppearance({chaperone_height:height})), '', {cls:'fw-slide-row'});
      switchSetting('Floor Bounds Always On', v.chaperone_floor, on => setAppearance({chaperone_floor:on}));
    });
  }
