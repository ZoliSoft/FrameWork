  // Polls update only the cards whose readings changed. Keep the header under the pointer
  // and leave other cards (including the incident controls) attached to the page.
  function updateDiagnosticCards() {
    const status = diagnosticsStatus, target = diagnosticsElement;
    if (status?.error && target.children.length === 1 && target.children[0].className === 'fw-error' &&
        target.children[0].textContent === status.error) return;
    const kept = new Map(Array.from(target.children, el => [el.dataset.fwComponent, el]));
    function readingCard(id, title, readings, build) {
      const shown = kept.get(id), key = JSON.stringify(readings);
      if (shown) {
        const body = shown.children[1];
        if (body && key !== shown.fwReadings) {
          const fresh = node('div');
          build(fresh);
          morphChildren(body, Array.from(fresh.children));
        }
        shown.fwReadings = key;
        return shown;
      }
      const el = card(id, title, build);
      el.fwReadings = key;
      return el;
    }
    const cards = diagnosticCards(status, readingCard);
    for (let i = 0; i < cards.length; i++) {
      if (cards[i] !== target.children[i]) target.insertBefore(cards[i], target.children[i] || null);
    }
    while (target.children.length > cards.length) target.children[target.children.length - 1].remove();
  }
  function diagnosticCards(status, readingCard) {
    if (!status) return [node('p', 'Reading system and connection state…', 'fw-muted')];
    if (status.error) return [node('p', status.error, 'fw-error')];
    const cells = [];
    const value = (number, suffix = '') => number == null ? 'Unavailable' : `${number}${suffix}`;
    const rowsCard = (title, id, rows) => readingCard(id, title, rows, box => {
      for (const [label, reading] of rows) box.appendChild(append(node('div', null, 'fw-diagnostic-row'),
        node('span', label), node('span', reading)));
    });
    const sys = status.system || {}, net = status.connection || {};
    const battery = sys.battery || {}, gpu = sys.gpu || {}, memory = sys.memory || {};
    const storage = sys.storage || {}, systemStorage = sys.system_storage || {};
    const fan = sys.fan || {};
    const stream = net.stream_telemetry && typeof net.stream_telemetry === 'object' ? net.stream_telemetry : {};
    cells.push(rowsCard('System Status', 'framework.status', [
      ['Battery', battery.percent == null ? 'Unavailable' : `${battery.percent}% · ${battery.state}`],
      ['CPU load', sys.cpu_percent == null ? 'Waiting for next reading' : `${sys.cpu_percent}%`],
      ['GPU load', value(gpu.percent, '%')],
      ['Memory used', memory.used_mib == null ? 'Unavailable' : `${memory.used_mib} / ${memory.total_mib} MiB`],
      ['System disk free', systemStorage.free_gib == null ? 'Unavailable' : `${systemStorage.free_gib} / ${systemStorage.total_gib} GiB`],
      ['User disk free', storage.free_gib == null ? 'Unavailable' : `${storage.free_gib} / ${storage.total_gib} GiB`],
      ['CPU temperature', value(sys.cpu_temp_c, ' °C')],
      ['GPU temperature', value(sys.gpu_temp_c, ' °C')],
      ['Fan speed', value(fan.rpm, ' RPM')],
      ['Fan output', value(fan.output_percent, '%')],
      ['Fan alarm', fan.alarm == null ? 'Unavailable' : fan.alarm ? 'Alarm' : 'Clear'],
    ]));
    const conflicts = status.conflicts || {};
    const issues = Array.isArray(conflicts.issues) ? conflicts.issues : [];
    cells.push(rowsCard('Compatibility', 'framework.conflicts', issues.length
      ? issues.map(issue => [issue.name || 'Conflict', issue.detail || 'Review the conflicting app'])
      : [['Conflicting apps', 'None detected'], ['Fan control', conflicts.fan_safe ? 'Single owner verified' : 'Ownership unavailable']]));
    cells.push(...connectionCard(status, net, stream, value, readingCard));
    return cells;
  }
  const SOURCE_LABELS = {stream:'Stream', wifi:'Wi-Fi', pc:'PC'};
  const HEALTH_LABELS = {good:'Streaming well', degraded:'Streaming with issues', idle:'Not streaming from a PC'};
  const wifiBand = mhz => mhz == null ? null : mhz < 3000 ? '2.4 GHz' : mhz < 5925 ? '5 GHz' : '6 GHz';
  // Everything between the PC and this Frame, a card each: the stream links with overall
  // health, the Frame's Wi-Fi underneath them, FrameWork's own Steam bridges, the event history.
  function connectionCard(status, net, stream, value, readingCard) {
    const row = (box, label, reading) => box.appendChild(append(node('div', null, 'fw-diagnostic-row'),
      node('span', label), node('span', reading)));
    const health = status.health || null, summary = health?.summary || {};
    const wifi = net.wifi || {}, bridge = net.framework || {};
    const links = Array.isArray(stream.links) ? stream.links : [];
    const cards = [];
    const age = stream.state === 'last_seen' && stream.observed_at != null
      ? Math.max(0, status.sampled_at - stream.observed_at) : null;
    cards.push(readingCard('framework.connection.stream', 'PC Streaming', [!!health, summary.state, summary.issues, stream.state, links, age], box => {
      if (health) {
        const state = summary.state || 'idle';
        box.appendChild(append(node('div', null, 'fw-health-state fw-health-' + state),
          node('span', null, 'fw-health-dot'), node('span', HEALTH_LABELS[state] || HEALTH_LABELS.idle)));
        if (summary.issues?.length) row(box, 'Issues now', summary.issues.join(', '));
      }
      row(box, 'Reading', stream.state === 'live' ? 'Live from SteamVR'
        : age !== null
          ? `Last shown ${age}s ago` : 'Waiting for Steam streaming status');
      for (const link of links) {
        row(box, link.name, link.connected ? `Connected · ${link.quality || 'quality unavailable'}` : 'Disconnected');
        if (link.connected) row(box, `${link.name} loss · ping`,
          `${value(link.packet_loss_percent, '%')} · ${value(link.ping_ms, ' ms')}`);
      }
    }));
    cards.push(readingCard('framework.connection.wifi', 'Frame Wi-Fi', [wifi, net.interface, net.gateway], box => {
      row(box, 'Wi-Fi', wifi.connected == null ? 'Unavailable' : wifi.connected ? 'Connected' : 'Disconnected');
      if (wifi.connected) {
        const band = wifiBand(wifi.frequency_mhz);
        row(box, 'Signal', `${value(wifi.signal_dbm, ' dBm')}${band ? ` · ${band} (${wifi.frequency_mhz} MHz)` : ''}`);
        row(box, 'Link rate', wifi.rx_mbps == null || wifi.tx_mbps == null ? 'Unavailable' :
          `RX ${wifi.rx_mbps} / TX ${wifi.tx_mbps} Mbit/s`);
      }
      row(box, 'Network route', net.interface ? `${net.interface} → ${net.gateway || 'gateway unavailable'}` : 'Unavailable');
    }));
    cards.push(readingCard('framework.connection.bridges', 'FrameWork', bridge, box => {
      row(box, 'Steam Dashboard', bridge.dashboard ? 'Connected' : 'Disconnected');
      row(box, 'FrameWork taskbar', bridge.taskbar ? 'Connected' : 'Disconnected');
    }));
    if (health) cards.push(readingCard('framework.connection.health', 'Recent Events', [health.events, summary.recent_minutes, summary.recent_warnings], box => {
      row(box, `Warnings, last ${summary.recent_minutes || 10} min`, String(summary.recent_warnings || 0));
      const events = Array.isArray(health.events) ? health.events : [];
      if (!events.length) box.appendChild(node('p', 'No connection events recorded yet.', 'fw-muted'));
      for (const event of events.slice(0, healthExpanded ? 30 : 6)) {
        const item = node('div', null, 'fw-event fw-event-' + event.level);
        const count = event.count > 1 ? ` (×${event.count})` : '';
        append(item, node('span', new Date(event.at * 1000).toLocaleTimeString(), 'fw-event-time'),
          node('span', `${SOURCE_LABELS[event.source] || ''} · ${event.text}${count}`, 'fw-event-text'));
        for (const near of event.nearby || []) item.appendChild(node('span',
          `Nearby: ${SOURCE_LABELS[near.source] || ''} · ${near.text} (${near.offset > 0 ? '+' : ''}${near.offset}s)`, 'fw-event-near'));
        box.appendChild(item);
      }
      const buttons = [];
      if (events.length > 6) buttons.push(action(healthExpanded ? 'Show fewer' : 'Show more', () => {
        healthExpanded = !healthExpanded; render(); }));
      if (events.length) buttons.push(action('Clear history', async () => {
        const reply = await call('connection_clear');
        if (!reply.ok) { setError(reply.error || 'Could not clear history'); return; }
        if (diagnosticsStatus) diagnosticsStatus = {...diagnosticsStatus, health:reply.value};
        render();
      }));
      if (buttons.length) box.appendChild(line(...buttons));
    }));
    const capture = status.incidents;
    if (capture) cards.push(readingCard('framework.connection.incidents', 'Incident Capture', capture, box => incidentCard(box, capture)));
    return cards;
  }
  // Optional, bounded capture of serious connection events (off by default). Files stay on this
  // Frame until exported (to the Logs folder) or pulled with the PC's Get Logs.
  function incidentCard(box, capture) {
    const limits = capture.limits || {};
    const toggle = switchInput(capture.enabled, 'Capture incidents');
    toggle.addEventListener('change', async () => {
      toggle.disabled = true;
      const reply = await call('set_incident_capture', {enabled:toggle.checked});
      if (!reply.ok) setError(reply.error || 'Could not change Incident Capture');
      else if (diagnosticsStatus) diagnosticsStatus = {...diagnosticsStatus, incidents:reply.value};
      render();
    });
    box.appendChild(append(node('label', null, 'fw-diagnostic-row'), node('span', 'Capture incidents'), toggle));
    box.appendChild(node('p', 'Saves the minute around a serious stream, Wi-Fi or PC event, on this Frame: ' +
      `up to ${limits.per_day || 20} a day, kept ${limits.retention_days || 7} days (${limits.max_mb || 5} MB).`, 'fw-muted'));
    if (capture.collecting) box.appendChild(node('p', 'Capturing an incident now…', 'fw-muted'));
    const list = Array.isArray(capture.incidents) ? capture.incidents : [];
    if (!list.length) box.appendChild(node('p', capture.enabled ? 'No incidents captured yet.' : 'No incidents.', 'fw-muted'));
    const update = reply => {
      if (!reply.ok) { setError(reply.error || 'Incident action failed'); return; }
      if (diagnosticsStatus) diagnosticsStatus = {...diagnosticsStatus, incidents:reply.value};
      incidentExported = reply.value?.exported || '';
      render();
    };
    for (const item of list.slice(0, incidentsExpanded ? 50 : 5)) {
      const row = node('div', null, 'fw-event fw-event-' + (item.severity === 'bad' ? 'bad' : 'warn'));
      append(row, node('span', new Date(item.at * 1000).toLocaleString(), 'fw-event-time'),
        node('span', `${SOURCE_LABELS[item.source] || ''} · ${item.trigger || 'Incident'}`, 'fw-event-text'));
      if (incidentShown?.id === item.id) {
        const record = incidentShown;
        const samples = (record.samples?.before?.length || 0) + (record.samples?.after?.length || 0);
        row.appendChild(node('span', `${samples} readings · ${record.events?.length || 0} events · ` +
          `${record.log?.length || 0} log lines`, 'fw-event-near'));
        for (const event of (record.events || []).slice(0, 8)) row.appendChild(node('span',
          `${new Date(event.at * 1000).toLocaleTimeString()} ${SOURCE_LABELS[event.source] || ''} · ${event.text}`, 'fw-event-near'));
      }
      row.appendChild(line(
        action(incidentShown?.id === item.id ? 'Hide' : 'View', async () => {
          if (incidentShown?.id === item.id) { incidentShown = null; render(); return; }
          const reply = await call('incident_get', {id:item.id});
          if (!reply.ok) { setError(reply.error || 'Could not open the incident'); return; }
          incidentShown = reply.value; render();
        }),
        action('Export', async () => update(await call('incident_export', {id:item.id}))),
        action('Delete', async () => update(await call('incident_delete', {id:item.id})))));
      box.appendChild(row);
    }
    const buttons = [];
    if (list.length > 5) buttons.push(action(incidentsExpanded ? 'Show fewer' : 'Show all', () => {
      incidentsExpanded = !incidentsExpanded; render(); }));
    if (list.length) {
      buttons.push(action('Export all', async () => update(await call('incident_export', {}))));
      buttons.push(action(incidentDeleteArmed ? 'Tap again to delete all' : 'Delete all', async () => {
        if (!incidentDeleteArmed) {
          incidentDeleteArmed = true; render();
          setTimeout(() => { incidentDeleteArmed = false; render(); }, 4000);
          return;
        }
        incidentDeleteArmed = false;
        update(await call('incident_delete', {all:true, confirm:true}));
      }, incidentDeleteArmed ? 'fw-danger' : ''));
    }
    if (buttons.length) box.appendChild(line(...buttons));
    if (incidentExported) box.appendChild(node('p', 'Exported to ' + incidentExported, 'fw-muted'));
  }
  function renderDiagnostics() {
    diagnosticsElement = node('div', null, 'fw-diagnostic-content');
    updateDiagnosticCards();
    content.appendChild(diagnosticsElement);
  }
  // SteamVR setting controls remain visible with their last saved values when the owner is down.
  // locked: shown as configured, but only changeable while a PC stream is running.
  // `invert`: the switch reads the opposite of the setting ("Disable …" over an enable key).
  // `reason` (from vrContext): why the row can't be changed now, shown only while it can't.
  function vrToggle(label, name, values, reason, help, locked = false, invert = false) {
    const box = switchInput(values?.[name] === !invert, label);
    box.disabled = !values || locked;
    box.addEventListener('change', () => { box.disabled = true; tweakAction('set_vr_setting', {name, value:invert ? !box.checked : box.checked}); });
    setting(label, box, help, {label:true, locked, why:box.disabled ? reason : ''});
  }
  function vrChoice(label, name, values, options, reason, help, locked = false) {
    setting(label, segmented(label, options, values?.[name], value => tweakAction('set_vr_setting', {name, value}),
      !values || locked), help, {locked, why:!values || locked ? reason : ''});
  }
  function vrStepper(label, name, values, {min, max, step, format, less, more}, reason, help, locked = false) {
    const value = values?.[name];
    const set = next => tweakAction('set_vr_setting', {name, value:Math.round(Math.min(max, Math.max(min, next)) * 1000) / 1000});
    setting(label, stepControl(label, values ? format(value) : '—', () => set(value - step), () => set(value + step),
      {lessLabel:less, moreLabel:more, canLess:value > min, canMore:value < max, disabled:!values || locked}), help,
      {locked, why:!values || locked ? reason : ''});
  }
