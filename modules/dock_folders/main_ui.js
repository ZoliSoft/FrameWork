/* FrameWork panel in Steam's main overlay. All nodes are owned by this module. */
(() => {
  'use strict';
  if (window.FrameWorkUI?.dispose) window.FrameWorkUI.dispose();
  const PANEL = '@panel';
  const css = `
  #framework-main{--fw-accent:var(--fw-theme-accent,#a675ff);--fw-accent-soft:var(--fw-theme-accent-soft,#7050b8);
    --fw-accent-blue:var(--fw-theme-blue,#30b9ff);--fw-inactive:var(--fw-theme-inactive,#8795a5);
    --fw-scroll-track:var(--fw-theme-scroll-track,#17283b);--fw-scroll-thumb:var(--fw-theme-scroll-thumb,#6555b5);
    --fw-surface:var(--fw-theme-surface,#111e2c);--fw-surface-raised:var(--fw-theme-surface-raised,#1a2e42);
    --fw-text:var(--fw-theme-text,#f4f8ff);--fw-border:var(--fw-theme-border,#547b9a);
    --fw-control:var(--fw-theme-control,#29445e);--fw-control-hover:var(--fw-theme-control-hover,#40739a);
    --fw-focus:var(--fw-theme-focus,#9ad5ff);--fw-danger:var(--fw-theme-danger,#562e3c);
    position:fixed;z-index:99999;top:11px;right:11px;width:min(500px,92vw);
    max-height:86vh;overflow:hidden;border-radius:15px;background:var(--fw-surface);color:var(--fw-text);
    border:1px solid var(--fw-border);box-shadow:0 12px 45px #000b;font:17px system-ui,sans-serif;
    padding:0;box-sizing:border-box;display:none;flex-direction:row;text-align:left;
    transform:scale(.9);transform-origin:top right;scrollbar-color:var(--fw-scroll-thumb) var(--fw-scroll-track)}
  #framework-main *{box-sizing:border-box}
  #framework-main .fw-content{flex:1;min-width:0;min-height:0;overflow:auto;padding:16px 18px 44px}
  #framework-main .fw-rail{width:56px;flex:0 0 56px;align-self:stretch;display:flex;flex-direction:column;
    align-items:center;gap:8px;padding:14px 5px 10px;border-left:1px solid var(--fw-border);background:var(--fw-surface-raised)}
  #framework-main .fw-rail-bottom{margin-top:auto}
  #framework-main button.fw-rail-tab{position:relative;width:44px;min-width:44px;height:48px;min-height:48px;
    padding:3px;border:0;background:transparent;display:grid;place-items:center}
  #framework-main button.fw-rail-tab:hover{background:var(--fw-theme-symbol-hover,#274863)}
  #framework-main button.fw-rail-tab.fw-active{background:var(--fw-theme-selected,#353365)}
  #framework-main button.fw-rail-tab.fw-active::after{content:'';position:absolute;left:10px;right:10px;bottom:2px;
    height:3px;border-radius:3px;background:var(--fw-accent);box-shadow:0 0 8px var(--fw-accent)}
  #framework-main button.fw-rail-tab .fw-symbol{width:32px;height:32px}
  #framework-main *{scrollbar-color:var(--fw-scroll-thumb) var(--fw-scroll-track)}
  #framework-main::-webkit-scrollbar,#framework-main *::-webkit-scrollbar{width:10px;height:10px}
  #framework-main::-webkit-scrollbar-track,#framework-main *::-webkit-scrollbar-track{background:var(--fw-scroll-track);border-radius:10px}
  #framework-main::-webkit-scrollbar-thumb,#framework-main *::-webkit-scrollbar-thumb{background:linear-gradient(var(--fw-accent-blue),var(--fw-scroll-thumb));border:2px solid var(--fw-scroll-track);border-radius:10px}
  #framework-main .fw-head{display:flex;align-items:center;gap:7px;margin-bottom:12px;font-weight:700;font-size:22px}
  #framework-main .fw-head-title{flex:1;min-width:0}
  #framework-main .fw-row{display:flex;gap:8px;align-items:center;margin:8px 0;flex-wrap:wrap}
  #framework-main button{background:var(--fw-control);color:var(--fw-text);border:1px solid var(--fw-border);
    padding:9px 13px;min-height:42px;border-radius:8px;font:inherit;cursor:pointer}
  #framework-main button:hover,#framework-main button:focus-visible{background:var(--fw-control-hover);outline:2px solid var(--fw-focus)}
  #framework-main button.fw-primary{background:var(--fw-theme-primary,#126796);border-color:var(--fw-theme-primary-edge,#62bdf0)}
  #framework-main button.fw-danger{background:var(--fw-danger);border-color:var(--fw-theme-danger-edge,#915166)}
  #framework-main button.fw-symbol-button{width:44px;min-width:44px;height:44px;min-height:44px;padding:2px;
    border:0;background:transparent;display:grid;place-items:center}
  #framework-main button.fw-symbol-button:hover{background:var(--fw-theme-symbol-hover,#274863);border-radius:9px}
  #framework-main .fw-tab{position:relative}
  #framework-main .fw-tab.fw-active::after{content:'';position:absolute;left:10px;right:10px;bottom:-4px;
    height:4px;border:2px solid var(--fw-accent);border-top:0;border-radius:0 0 4px 4px;box-shadow:0 2px 7px var(--fw-accent)}
  #framework-main .fw-state .fw-symbol path:last-child,#framework-main .fw-state .fw-symbol circle{stroke:var(--fw-inactive)}
  #framework-main .fw-state.fw-on .fw-symbol path:last-child,#framework-main .fw-state.fw-on .fw-symbol circle{stroke:var(--fw-accent);filter:drop-shadow(0 0 4px var(--fw-accent))}
  #framework-main .fw-symbol{width:39px;height:39px;display:block}
  #framework-main .fw-symbol stop:first-child,#framework-main .fw-logo stop:first-child{stop-color:var(--fw-accent-blue)}
  #framework-main .fw-symbol stop:last-child,#framework-main .fw-logo stop:last-child{stop-color:var(--fw-accent)}
  #framework-main .fw-rail-tab.fw-attention{box-shadow:0 0 0 2px var(--fw-theme-danger-edge,#915166);border-radius:9px}
  #framework-main .fw-code{font-family:monospace;background:var(--fw-surface-raised);padding:8px;border-radius:7px;overflow-wrap:anywhere}
  #framework-main .fw-tile-edit{position:absolute;top:0;left:0;z-index:2;width:31px!important;
    min-width:31px!important;height:31px!important;min-height:31px!important;padding:0!important}
  #framework-main .fw-tile-edit .fw-symbol{width:30px;height:30px}
  #framework-main .fw-icon-results{display:grid;grid-template-columns:repeat(auto-fill,minmax(78px,1fr));gap:6px;
    max-height:300px;overflow:auto;padding:2px}
  #framework-main button.fw-icon-option{display:flex;flex-direction:column;align-items:center;gap:4px;padding:6px 3px;
    font-size:11px;overflow-wrap:anywhere;min-width:0}
  #framework-main button.fw-icon-option:disabled{opacity:.45}
  #framework-main .fw-folder-row{display:flex;align-items:center;gap:6px;margin:8px 0}
  #framework-main button.fw-folder{flex:1;min-width:0;display:flex;align-items:center;gap:9px;text-align:left;font-weight:650}
  #framework-main .fw-folder-name{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
  #framework-main .fw-folder-count{flex:none;margin-left:auto;color:var(--fw-accent);font-variant-numeric:tabular-nums}
  #framework-main .fw-folder-row.fw-unlocked button.fw-folder{cursor:grab;touch-action:none;user-select:none}
  #framework-main .fw-folder-row.fw-dragging button.fw-folder{cursor:grabbing}
  #framework-main button.fw-folder-gear{width:38px;min-width:38px;height:38px;min-height:38px}
  #framework-main button.fw-folder-gear .fw-symbol{width:31px;height:31px}
  #framework-main button:disabled{opacity:.44;cursor:default}
  #framework-main input,#framework-main select{font:inherit;min-height:42px;border-radius:7px;
    background:var(--fw-theme-input,#23374c);color:var(--fw-text);border:1px solid var(--fw-theme-input-edge,#7192ae);padding:7px;max-width:100%}
  #framework-main input[type=checkbox]{min-height:0;width:23px;height:23px}
  #framework-main .fw-list{margin:8px 0 15px;display:flex;flex-direction:column;gap:8px}
  #framework-main .fw-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(87px,1fr));gap:10px;
    margin:10px 0 18px;min-height:36px;border-radius:10px}
  #framework-main .fw-grid.fw-unlocked{outline:1px dashed #587ba0;padding:5px}
  #framework-main .fw-tile{position:relative;min-width:0;padding:6px;border:1px solid var(--fw-theme-tile-edge,#3d607c);
    border-radius:10px;background:var(--fw-surface-raised)}
  #framework-main .fw-unlocked .fw-tile{touch-action:none}
  #framework-main .fw-tile,#framework-main .fw-tile *{user-select:none;-webkit-user-select:none;-webkit-user-drag:none}
  #framework-main .fw-drop-into{outline:2px solid var(--fw-accent)!important;outline-offset:2px;
    background:var(--fw-theme-drop-surface,#2e385d)!important;box-shadow:0 0 12px var(--fw-accent)}
  #framework-main .fw-folder-row{position:relative}
  #framework-main .fw-tile.fw-drop-before::before,#framework-main .fw-tile.fw-drop-after::after{
    content:'';position:absolute;top:5px;bottom:5px;width:4px;border-radius:3px;z-index:4;
    background:var(--fw-accent);box-shadow:0 0 9px var(--fw-accent)}
  #framework-main .fw-tile.fw-drop-before::before{left:-7px}
  #framework-main .fw-tile.fw-drop-after::after{right:-7px}
  #framework-main .fw-folder-row.fw-drop-before::before,#framework-main .fw-folder-row.fw-drop-after::after{
    content:'';position:absolute;left:5px;right:5px;height:4px;border-radius:3px;z-index:4;
    background:var(--fw-accent);box-shadow:0 0 9px var(--fw-accent)}
  #framework-main .fw-folder-row.fw-drop-before::before{top:-6px}
  #framework-main .fw-folder-row.fw-drop-after::after{bottom:-6px}
  #framework-main .fw-drag-hint{position:absolute;left:calc((100% - 56px)/2);bottom:57px;
    transform:translateX(-50%);display:none;z-index:9;max-width:calc(100% - 90px);padding:5px 11px;
    border:1px solid var(--fw-accent);border-radius:8px;background:var(--fw-surface-raised);
    color:var(--fw-text);font-size:13px;text-align:center;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;
    pointer-events:none;box-shadow:0 0 8px var(--fw-accent)}
  #framework-main.fw-drag-active .fw-drag-hint{display:block}
  #framework-main .fw-label{margin-bottom:-4px}
  #framework-main .fw-choices{display:flex;flex-wrap:wrap;gap:7px}
  #framework-main .fw-picker{position:relative}
  #framework-main button.fw-picker-toggle{width:100%;display:flex;align-items:center;gap:9px;text-align:left}
  #framework-main .fw-picker-name{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
  #framework-main .fw-picker-list{max-height:230px;overflow:auto;display:flex;flex-direction:column;gap:3px;
    margin-top:4px;padding:5px;border:1px solid var(--fw-accent-soft);border-radius:9px;background:var(--fw-scroll-track)}
  #framework-main button.fw-picker-option{display:flex;align-items:center;gap:9px;width:100%;text-align:left;background:transparent}
  #framework-main button.fw-picker-option[aria-selected="true"]{background:var(--fw-theme-selected,#353365);border-color:var(--fw-accent)}
  #framework-main .fw-picker-option span:last-child{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
  #framework-main .fw-picker-app-row{display:flex;align-items:stretch;gap:5px;min-height:52px}
  #framework-main .fw-picker-app-row .fw-picker-option{flex:1;min-width:0}
  #framework-main button.fw-ignore-app{flex:none;width:52px;min-width:52px;min-height:52px;padding:4px;border-radius:7px;
    color:var(--fw-theme-inactive,#aab3bf);background:transparent}
  #framework-main button.fw-ignore-app:hover{color:var(--fw-accent);border-color:var(--fw-accent)}
  #framework-main .fw-ignored-card{margin:16px 0 8px;border:1px solid var(--fw-border);
    border-radius:10px;background:var(--fw-surface-raised);overflow:hidden}
  #framework-main button.fw-ignored-toggle{display:flex;align-items:center;justify-content:space-between;
    width:100%;border:0;border-radius:0;background:transparent;text-align:left;font-weight:650}
  #framework-main .fw-ignored-body{padding:0 12px 8px;border-top:1px solid var(--fw-border)}
  #framework-main .fw-ignored-row{display:flex;align-items:center;gap:8px;margin:5px 0}
  #framework-main .fw-ignored-row span{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
  #framework-main button.fw-restore{flex:none;min-width:86px;padding:6px 10px;white-space:nowrap}
  #framework-main .fw-compact-row{display:flex;align-items:center;gap:8px;flex-wrap:nowrap;margin:8px 0}
  #framework-main .fw-compact-row .fw-grow{flex:1;min-width:0}
  #framework-main button.fw-compact{width:42px;min-width:42px;padding:5px}
  #framework-main .fw-confirm-backdrop{position:fixed;inset:0;z-index:10;display:grid;place-items:center;
    padding:16px;background:#000b}
  #framework-main .fw-confirm{width:min(100%,350px);padding:18px;border:1px solid var(--fw-accent);
    border-radius:11px;background:var(--fw-surface-raised);box-shadow:0 15px 35px #000b}
  #framework-main button.fw-choice{display:flex;align-items:center;gap:8px;font-size:15px;padding:6px 11px}
  #framework-main button.fw-choice[aria-checked="true"]{background:#2b3f8c;border-color:#9d66ff;
    box-shadow:0 0 0 2px #6c7de0}
  #framework-main button.fw-choice .fw-app-icon-shell{width:34px;height:34px;padding:2px}
  #framework-main button.fw-choice .fw-tile-icon{width:24px;height:24px}
  #framework-main button.fw-choice .fw-tile-fallback{font-size:13px}
  #framework-main .fw-tile.fw-selected{border-color:#b78cff;box-shadow:0 0 0 2px #6c7de0}
  #framework-main .fw-tile.fw-dragging{opacity:.76;border-color:var(--fw-accent);box-shadow:0 0 10px var(--fw-accent)}
  #framework-main .fw-folder-row.fw-dragging{opacity:.76}
  #framework-main .fw-trash-zone{position:absolute;left:calc((100% - 56px)/2);bottom:9px;transform:translateX(-50%);
    z-index:9;display:none;align-items:center;gap:7px;padding:7px 15px;border:2px solid var(--fw-theme-danger-edge,#915166);
    border-radius:12px;background:var(--fw-danger);box-shadow:0 6px 22px #000b;color:var(--fw-text)}
  #framework-main.fw-drag-active .fw-trash-zone{display:flex}
  #framework-main .fw-trash-zone:hover,#framework-main .fw-trash-zone.fw-drop-target{background:var(--fw-theme-danger-hover,#8d3a53);
    border-color:var(--fw-accent);box-shadow:0 0 14px var(--fw-accent),0 6px 22px #000b;
    transform:translateX(-50%) scale(1.08)}
  #framework-main .fw-trash-zone .fw-symbol{width:27px;height:27px;pointer-events:none}
  #framework-main .fw-tile-button{width:100%;min-height:86px;display:flex;flex-direction:column;align-items:center;
    justify-content:center;gap:5px;padding:5px;border:0;background:transparent;overflow-wrap:anywhere;font-size:12px}
  #framework-main .fw-tile-button:hover{background:#335675}
  #framework-main .fw-app-icon-shell{width:48px;height:48px;padding:3px;display:grid;place-items:center;
    background:linear-gradient(135deg,#30b9ff,#9d66ff);clip-path:polygon(27% 0,73% 0,100% 27%,100% 73%,73% 100%,27% 100%,0 73%,0 27%)}
  #framework-main .fw-app-icon-face{width:100%;height:100%;display:grid;place-items:center;
    background:#17283b;clip-path:polygon(27% 0,73% 0,100% 27%,100% 73%,73% 100%,27% 100%,0 73%,0 27%)}
  #framework-main .fw-tile-icon{width:35px;height:35px;object-fit:contain}
  #framework-main .fw-tile-fallback{font-size:18px;font-weight:750;color:#c9e6ff}
  #framework-main .fw-tile-name{width:100%;text-align:center;line-height:1.15;overflow-wrap:anywhere}
  #framework-main .fw-tile-close{position:absolute;top:0;right:0;z-index:2;width:31px!important;
    min-width:31px!important;height:31px!important;min-height:31px!important;padding:0!important}
  #framework-main .fw-tile-close .fw-symbol{width:28px;height:28px}
  #framework-main .fw-count{position:absolute;bottom:4px;left:6px;min-width:18px;height:18px;border-radius:9px;background:#9d66ff;color:#fff;font-size:12px;line-height:18px;text-align:center}
  #framework-main .fw-running{position:absolute;bottom:4px;left:50%;width:14px;height:3px;margin-left:-7px;border-radius:2px;background:#30b9ff}
  #framework-main .fw-item{background:var(--fw-surface-raised);padding:9px;border-radius:9px;display:flex;
    justify-content:space-between;align-items:center;gap:9px;min-width:0}
  #framework-main .fw-item-label{flex:1;min-width:0;overflow-wrap:anywhere}
  #framework-main .fw-foldout{margin:4px 0 14px 12px;padding:5px 0 3px 12px;border-left:2px solid var(--fw-border)}
  #framework-main .fw-muted{color:#a9c1d7;font-size:14px}
  #framework-main .fw-section{font-weight:650;margin:16px 0 7px;font-size:18px}
  #framework-main .fw-error{color:#ffb1af;font-size:14px;margin:7px 0}
  #framework-main .fw-form{display:flex;flex-direction:column;gap:10px;margin-top:12px}
  #framework-main .fw-form label{display:flex;flex-direction:column;gap:5px}
  #framework-main .fw-preview{display:flex;gap:10px;align-items:center;background:var(--fw-surface-raised);padding:10px;border-radius:9px}
  #framework-main .fw-cooling-status{display:flex;align-items:center;gap:9px;padding:10px 12px;
    border:1px solid var(--fw-border);border-radius:10px;background:var(--fw-surface-raised);margin:8px 0 14px}
  #framework-main .fw-cooling-dot{width:10px;height:10px;flex:none;border-radius:50%;
    background:var(--fw-accent);box-shadow:0 0 9px var(--fw-accent)}
  #framework-main .fw-cooling-status.fw-alert .fw-cooling-dot{background:var(--fw-theme-danger-edge,#915166);box-shadow:none}
  #framework-main .fw-cooling-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:9px}
  #framework-main .fw-diagnostic-card{margin:12px 0;padding:11px;border:1px solid var(--fw-border);
    border-radius:10px;background:var(--fw-surface-raised)}
  #framework-main .fw-diagnostic-title{font-size:18px;font-weight:700;margin-bottom:8px}
  #framework-main .fw-diagnostic-row{display:flex;align-items:baseline;justify-content:space-between;gap:10px;
    padding:5px 0;border-top:1px solid var(--fw-theme-row-edge,#34516a)}
  #framework-main .fw-diagnostic-row span:last-child{text-align:right;font-variant-numeric:tabular-nums}
  #framework-main .fw-cooling-card{padding:13px;border:1px solid var(--fw-border);border-radius:10px;
    background:var(--fw-surface-raised);min-width:0}
  #framework-main .fw-cooling-value{display:block;color:var(--fw-text);font-size:25px;font-weight:700;line-height:1.2}
  #framework-main .fw-cooling-label{display:block;color:var(--fw-inactive);font-size:13px;margin-top:4px}
  #framework-main .fw-cooling-profile{margin:16px 0 8px}
  #framework-main button.fw-cooling-profile-toggle{width:100%;text-align:left}
  #framework-main .fw-curve-row{display:flex;align-items:center;gap:8px;margin:6px 0}
  #framework-main .fw-curve-temp{flex:1;min-width:0}
  #framework-main .fw-curve-pwm{min-width:42px;text-align:center;font-weight:700}
  #framework-main button.fw-curve-step{min-width:42px;padding:5px}
  #framework-main .fw-curve-preview{width:100%;height:98px;margin:7px 0;display:block;
    border:1px solid var(--fw-border);border-radius:8px;background:var(--fw-surface-raised)}
  `;
  const style = document.createElement('style');
  style.dataset.framework = '1'; style.textContent = css;
  (document.head || document.documentElement).appendChild(style);
  const panel = document.createElement('div');
  panel.id = 'framework-main'; panel.dataset.framework = '1';
  panel.setAttribute('role', 'dialog'); panel.setAttribute('aria-label', 'FrameWork panel');
  (document.body || document.documentElement).appendChild(panel);
  const callbacks = new Map();
  let sequence = 0, glyphSequence = 0, snapshot = null, visible = false, page = 'home';
  let expandedFolder = '', addDestination = PANEL, addChoice = '', addName = '';
  let addMode = 'app', newFolderName = '', folderEditId = '', locationOpen = false;
  let layoutUnlocked = false, selected = null, edit = null, editName = '', appPickerOpen = false;
  let exitConfirm = false, removeFolderId = '', ignoredOpen = false;
  // Custom icon chooser shared by Add and Edit; addIcon is the Add page's pending choice.
  let iconPicker = {open:false, source:'system', query:'', results:null, loading:false}, addIcon = null;
  let coolingStatus = null, coolingLoading = false, coolingLiveElement = null, coolingDetailElement = null;
  let diagnosticsStatus = null, diagnosticsLoading = false, diagnosticsElement = null;
  let tweaksStatus = null, tweaksLoading = false, repairConfirm = false;
  let coolingDraft = null, coolingDirty = false, coolingPickerOpen = false;
  let content = null, dragHint = null, pickerListElement = null, renderedPage = '';
  let audioContext = null;
  let press = null, suppressClick = null, dropMarked = null;
  let stopped = false, error = '', lease = Date.now();
  const watchdog = setInterval(() => { if (Date.now() - lease > 18000) dispose(); }, 4000);
  const coolingPoll = setInterval(() => { if (visible && page === 'cooling') refreshCooling(); }, 3000);
  const diagnosticsPoll = setInterval(() => { if (visible && page === 'diagnostics') refreshDiagnostics(); }, 5000);
  const tweaksPoll = setInterval(() => { if (visible && page === 'tweaks') refreshTweaks(); }, 5000);
  function node(tag, text, cls) {
    const el = document.createElement(tag);
    if (text !== undefined && text !== null) el.textContent = String(text);
    if (cls) el.className = cls;
    return el;
  }
  function append(parent, ...children) { for (const child of children) parent.appendChild(child); return parent; }
  function line(...children) { return append(node('div', null, 'fw-row'), ...children); }
  function playSound(kind = 'tap') {
    if (snapshot?.config?.modules?.dock_folders?.sound_enabled === false) return;
    const Audio = window.AudioContext || window.webkitAudioContext;
    if (!Audio) return;
    try {
      if (!audioContext) audioContext = new Audio();
      audioContext.resume?.().catch?.(() => {});
      const notes = kind === 'close' ? [560, 390] : kind === 'tab' ? [520, 700] : [620];
      const start = audioContext.currentTime;
      notes.forEach((frequency, index) => {
        const oscillator = audioContext.createOscillator();
        const gain = audioContext.createGain();
        const at = start + index * 0.055;
        oscillator.type = 'sine'; oscillator.frequency.value = frequency;
        gain.gain.setValueAtTime(0.0001, at);
        gain.gain.exponentialRampToValueAtTime(0.028, at + 0.012);
        gain.gain.exponentialRampToValueAtTime(0.0001, at + 0.095);
        oscillator.connect(gain); gain.connect(audioContext.destination);
        oscillator.start(at); oscillator.stop(at + 0.1);
      });
    } catch (_) { /* Audio is optional when the web renderer cannot play it. */ }
  }
  function action(text, click, cls, disabled = false, soundKind = 'tap') {
    const btn = node('button', text, cls || ''); btn.type = 'button'; btn.disabled = disabled;
    btn.addEventListener('click', event => { try { if (!btn.disabled) playSound(soundKind); click(event); }
      catch (e) { setError(String(e)); } });
    return btn;
  }
  function svgNode(tag, attributes = {}) {
    const el = document.createElementNS('http://www.w3.org/2000/svg', tag);
    for (const [key, value] of Object.entries(attributes)) el.setAttribute(key, String(value));
    return el;
  }
  function glyph(kind) {
    const id = 'fw-glyph-' + ++glyphSequence;
    const svg = svgNode('svg', {viewBox:'0 0 64 64',class:'fw-symbol','aria-hidden':'true'});
    const gradient = svgNode('linearGradient', {id,x1:'0%',y1:'0%',x2:'100%',y2:'100%'});
    append(gradient, svgNode('stop', {offset:'0%','stop-color':'var(--fw-accent-blue)'}),
      svgNode('stop', {offset:'100%','stop-color':'var(--fw-accent)'}));
    svg.appendChild(append(svgNode('defs'), gradient));
    if (kind !== 'gear' && kind !== 'trash') svg.appendChild(svgNode('path',
      {d:'M20 3H44L61 20V44L44 61H20L3 44V20Z',fill:'var(--fw-surface)',
        stroke:`url(#${id})`,'stroke-width':'3'}));
    // Module tab drawings fill the whole square; shrink them to sit inside the octagon.
    const target = ['apps', 'fan', 'heartbeat'].includes(kind)
      ? svg.appendChild(svgNode('g', {transform:'translate(7.7 7.7) scale(0.76)'})) : svg;
    const paths = {
      lock:'M24 29V24a8 8 0 0 1 16 0v5 M22 29h20v17H22z M32 36v5',
      unlock:'M24 29V24a8 8 0 0 1 15-4 M22 29h20v17H22z M32 36v5',
      plus:'M32 20v24 M20 32h24',
      close:'M23 23l18 18 M41 23L23 41',
      attach:'M20 20v24 M45 32H26 M33 25l-7 7 7 7',
      back:'M39 21L27 32l12 11',
      trash:'M20 20h24 M25 20l2 31h10l2-31 M28 16h8 M30 26v18 M34 26v18',
      apps:'M17 17h12v12H17z M35 17h12v12H35z M17 35h12v12H17z M35 35h12v12H35z',
      pencil:'M18 46l3-11 19-19 8 8-19 19z M37 19l8 8 M21 35l8 8',
      wrench:'M44 15a10 10 0 0 0-12 13L16 44l4 4 16-16a10 10 0 0 0 13-12l-6 6-6-1-1-6z',
    };
    if (kind === 'heartbeat') {
      target.appendChild(svgNode('path', {d:'M7 33h10l6-11 8 22 7-16 4 5h15',fill:'none',
        stroke:`url(#${id})`,'stroke-width':'4.5','stroke-linecap':'round','stroke-linejoin':'round'}));
    } else if (kind === 'fan') {
      target.appendChild(svgNode('circle', {cx:32,cy:32,r:24,fill:'none',stroke:`url(#${id})`,
        'stroke-width':'3'}));
      for (const angle of [0, 120, 240]) target.appendChild(svgNode('path',
        {d:'M30 28C22 27 19 19 23 15C29 10 38 17 36 29Z',fill:`url(#${id})`,
          transform:`rotate(${angle} 32 32)`}));
      target.appendChild(svgNode('circle', {cx:32,cy:32,r:4,fill:'var(--fw-surface)',
        stroke:`url(#${id})`,'stroke-width':'2'}));
    } else if (kind === 'gear') {
      // A simple eight-tooth silhouette reads clearly at the header's small size.
      svg.appendChild(svgNode('path', {d:'M29 14h6l1.4 5.2 4.1 1.7 4.7-2.7 4.2 4.2-2.7 4.7 1.7 4.1L54 32v6l-5.2 1.4-1.7 4.1 2.7 4.7-4.2 4.2-4.7-2.7-4.1 1.7L35 57h-6l-1.4-5.2-4.1-1.7-4.7 2.7-4.2-4.2 2.7-4.7-1.7-4.1L10 38v-6l5.2-1.4 1.7-4.1-2.7-4.7 4.2-4.2 4.7 2.7 4.1-1.7z',
        fill:'none',stroke:`url(#${id})`,'stroke-width':'2.5','stroke-linejoin':'round',transform:'translate(0 -3)'}));
      svg.appendChild(svgNode('circle', {cx:32,cy:32,r:6.5,fill:'none',stroke:`url(#${id})`,'stroke-width':'2.5'}));
    } else target.appendChild(svgNode('path', {d:paths[kind],fill:'none',stroke:`url(#${id})`,
      'stroke-width':'4','stroke-linecap':'round','stroke-linejoin':'round'}));
    return svg;
  }
  function iconAction(kind, label, click, extraClass = '', soundKind = 'tap') {
    const btn = action(null, click, 'fw-symbol-button' + (extraClass ? ' ' + extraClass : ''), false, soundKind);
    btn.title = label; btn.setAttribute('aria-label', label); btn.appendChild(glyph(kind));
    return btn;
  }
  function field(placeholder, value = '') {
    const input = node('input'); input.type = 'text'; input.maxLength = 100;
    input.placeholder = placeholder; input.value = value; return input;
  }
  function setError(message) { error = String(message || '').slice(0, 300); render(); }
  function call(act, arg = {}) {
    return new Promise(resolve => {
      if (stopped || typeof window.frameworkCall !== 'function') {
        resolve({ok:false,error:'Local service is not connected'}); return;
      }
      const id = ++sequence; callbacks.set(id, resolve);
      try { window.frameworkCall(JSON.stringify({id,action:act,arg})); }
      catch (e) { callbacks.delete(id); resolve({ok:false,error:String(e)}); }
      setTimeout(() => { if (callbacks.has(id)) { callbacks.delete(id); resolve({ok:false,error:'Request timed out'}); } }, 7000);
    });
  }
  function receive(id, reply) { const cb = callbacks.get(id); if (cb) { callbacks.delete(id); cb(reply); } }
  async function request(act, arg = {}) {
    const resp = await call(act, arg);
    if (!resp.ok) { setError(resp.error || 'Action failed'); return null; }
    error = '';
    if (resp.value?.config) receiveState(resp.value); else render();
    return resp.value;
  }
  function dock() { return snapshot.config.modules.dock_folders; }
  function appsEnabled() { return snapshot?.config?.modules?.dock_folders?.enabled !== false; }
  function coolingEnabled() { return snapshot?.config?.modules?.cooling?.enabled !== false; }
  function diagnosticsEnabled() { return snapshot?.config?.modules?.diagnostics?.enabled !== false; }
  function tweaksEnabled() { return snapshot?.config?.modules?.tweaks?.enabled !== false; }
  function pcStuck() { return tweaksEnabled() && !!snapshot?.pc_desktop?.stuck; }
  function firstPage() {
    return appsEnabled() ? 'home' : coolingEnabled() ? 'cooling' :
      diagnosticsEnabled() ? 'diagnostics' : tweaksEnabled() ? 'tweaks' : 'manage';
  }
  function coolingConfig() { return snapshot?.config?.modules?.cooling || {profile:'stock'}; }
  function fanPercent(pwm, maximum = 98) { return Math.round(pwm * 100 / maximum) + '%'; }
  async function refreshCooling() {
    if (coolingLoading || !visible || page !== 'cooling' || !coolingEnabled()) return;
    coolingLoading = true;
    const reply = await call('cooling_status');
    coolingLoading = false;
    if (!visible || page !== 'cooling') return;
    coolingStatus = reply.ok ? reply.value : {error:reply.error || 'Readings unavailable'};
    if (coolingLiveElement && coolingDetailElement && !coolingStatus.error) {
      coolingLiveElement.replaceChildren(...coolingLive(coolingStatus));
      coolingDetailElement.textContent = coolingDetail(coolingStatus);
    } else render();
  }
  async function refreshDiagnostics() {
    if (diagnosticsLoading || !visible || page !== 'diagnostics' || !diagnosticsEnabled()) return;
    diagnosticsLoading = true;
    const reply = await call('diagnostics_status');
    diagnosticsLoading = false;
    if (!visible || page !== 'diagnostics') return;
    diagnosticsStatus = reply.ok ? reply.value : {error:reply.error || 'Readings unavailable'};
    if (diagnosticsElement) diagnosticsElement.replaceChildren(...diagnosticCards(diagnosticsStatus));
    else render();
  }
  async function refreshTweaks() {
    if (tweaksLoading || !visible || page !== 'tweaks' || !tweaksEnabled()) return;
    tweaksLoading = true;
    const reply = await call('tweaks_status');
    tweaksLoading = false;
    if (!visible || page !== 'tweaks') return;
    tweaksStatus = reply.ok ? reply.value : {error:reply.error || 'Tweaks unavailable'};
    render();
  }
  async function tweakAction(act, arg) {
    const reply = await call(act, arg);
    if (!reply.ok) { setError(reply.error || 'Action failed'); return; }
    error = ''; tweaksStatus = reply.value; render();
  }
  function folders() { return dock().folders || []; }
  function members(location) {
    return location === PANEL ? (dock().root_members || []) :
      (folders().find(f => f.id === location)?.members || []);
  }
  function receiveState(state) {
    if (!state?.config?.modules?.dock_folders) return;
    snapshot = state;
    if (!appsEnabled() && ['home','add','edit','folder_edit'].includes(page)) page = firstPage();
    if (page === 'cooling' && !coolingEnabled()) page = firstPage();
    if (page === 'diagnostics' && !diagnosticsEnabled()) page = firstPage();
    if (page === 'tweaks' && !tweaksEnabled()) page = firstPage();
    if (addDestination !== PANEL && !folders().some(f => f.id === addDestination)) addDestination = PANEL;
    if (expandedFolder && !folders().some(f => f.id === expandedFolder)) expandedFolder = '';
    if (folderEditId && !folders().some(f => f.id === folderEditId)) folderEditId = '';
    if (removeFolderId && !folders().some(f => f.id === removeFolderId)) removeFolderId = '';
    if (visible) {
      render();
      if (page === 'cooling' && !coolingStatus) refreshCooling();
      if (page === 'diagnostics' && !diagnosticsStatus) refreshDiagnostics();
      if (page === 'tweaks' && !tweaksStatus) refreshTweaks();
    }
  }
  function toggleMenu() {
    if (visible) { hide(); return false; }
    visible = true; page = snapshot ? firstPage() : 'home'; error = ''; render();
    if (page === 'cooling') refreshCooling();
    if (page === 'diagnostics') refreshDiagnostics();
    if (page === 'tweaks') refreshTweaks();
    call('get_state').then(r => { if (r.ok) receiveState(r.value);
      else setError(r.error || 'Could not refresh panel'); });
    call('menu_state', {open:true});
    return true;
  }
  function hide() {
    onPointerCancel();
    visible = false; layoutUnlocked = false; selected = null; edit = null; folderEditId = '';
    removeFolderId = ''; exitConfirm = false; repairConfirm = false;
    render(); call('menu_state', {open:false});
  }
  function onVisibilityChange() {
    if (!window.frameworkPanel && document.visibilityState === 'hidden' && visible) hide();
  }
  // In-page choice buttons instead of <select>: native select popups are separate
  // windows that the OpenVR panel cannot display or click.
  function choices(label, items, value, onChange) {
    const group = node('div', null, 'fw-choices');
    group.setAttribute('role', 'radiogroup'); group.setAttribute('aria-label', label);
    for (const item of items) {
      const btn = action(item.icon !== undefined ? null : item.name, () => onChange(item.id), 'fw-choice');
      if (item.icon !== undefined) append(btn, iconFrame(item.name, item.icon), node('span', item.name));
      btn.setAttribute('role', 'radio'); btn.dataset.fwChoice = item.id;
      btn.setAttribute('aria-checked', String(item.id === value));
      group.appendChild(btn);
    }
    return group;
  }
  function appPicker(items, value, onChange) {
    const chosen = items.find(item => item.key === value);
    const wrap = node('div', null, 'fw-picker');
    const toggle = action(null, () => { appPickerOpen = !appPickerOpen; locationOpen = false; render(); }, 'fw-picker-toggle');
    toggle.setAttribute('aria-label', 'Choose app');
    toggle.setAttribute('aria-expanded', String(appPickerOpen));
    if (chosen) toggle.appendChild(iconFrame(chosen.label, chosen.icon));
    append(toggle, node('span', chosen?.label || 'Select App...', 'fw-picker-name'),
      node('span', appPickerOpen ? '▴' : '▾'));
    wrap.appendChild(toggle);
    if (appPickerOpen) {
      const list = node('div', null, 'fw-picker-list');
      pickerListElement = list;
      list.setAttribute('role', 'listbox'); list.setAttribute('aria-label', 'Available apps');
      const placeholder = action('Select App...', () => { appPickerOpen = false; onChange(''); }, 'fw-picker-option');
      placeholder.dataset.fwChoice = '';
      placeholder.setAttribute('role', 'option'); placeholder.setAttribute('aria-selected', String(!value));
      list.appendChild(placeholder);
      for (const item of items) {
        const row = node('div', null, 'fw-picker-app-row');
        const option = action(null, () => { appPickerOpen = false; onChange(item.key); }, 'fw-picker-option');
        option.dataset.fwChoice = item.key;
        option.setAttribute('role', 'option'); option.setAttribute('aria-selected', String(item.key === value));
        append(option, iconFrame(item.label, item.icon), node('span', item.label));
        const ignore = action('−', async () => {
          const scroll = list.scrollTop;
          const result = await request('ignore_app', {key:item.key});
          if (result) {
            if (addChoice === item.key) addChoice = '';
            if (pickerListElement) pickerListElement.scrollTop = scroll;
          }
        }, 'fw-ignore-app');
        ignore.setAttribute('aria-label', 'Ignore ' + item.label);
        ignore.title = 'Ignore ' + item.label;
        list.appendChild(append(row, option, ignore));
      }
      wrap.appendChild(list);
    }
    return wrap;
  }
  function locationSelect(value, onChange) {
    const items = [{id:PANEL,name:'Panel apps'}, ...folders()];
    const selected = items.find(item => item.id === value) || items[0];
    const wrap = node('div', null, 'fw-picker');
    wrap.setAttribute('aria-label', 'Location');
    const toggle = action(null, () => { locationOpen = !locationOpen; appPickerOpen = false; render(); }, 'fw-picker-toggle');
    toggle.setAttribute('aria-label', 'Choose destination');
    toggle.setAttribute('aria-expanded', String(locationOpen));
    append(toggle, node('span', selected.name, 'fw-picker-name'), node('span', locationOpen ? '▴' : '▾'));
    wrap.appendChild(toggle);
    if (locationOpen) {
      const list = node('div', null, 'fw-picker-list');
      list.setAttribute('role', 'listbox');
      for (const item of items) {
        const option = action(item.name, () => { locationOpen = false; onChange(item.id); }, 'fw-picker-option');
        option.dataset.fwChoice = item.id;
        option.setAttribute('role', 'option'); option.setAttribute('aria-selected', String(item.id === value));
        list.appendChild(option);
      }
      wrap.appendChild(list);
    }
    return wrap;
  }
  function iconFrame(label, icon) {
    const shell = node('span', null, 'fw-app-icon-shell');
    const face = node('span', null, 'fw-app-icon-face');
    const fallback = node('span', label.slice(0, 2).toUpperCase(), 'fw-tile-fallback');
    if (icon) {
      const img = node('img', null, 'fw-tile-icon'); img.src = icon; img.alt = ''; img.draggable = false;
      fallback.style.display = 'none';
      img.addEventListener('error', () => { img.style.display = 'none'; fallback.style.display = ''; });
      face.appendChild(img);
    }
    face.appendChild(fallback); shell.appendChild(face); return shell;
  }
  function memberIcon(member, candidate) {
    return (member?.icon && snapshot.custom_icons?.[member.icon]) || candidate?.icon;
  }
  function resetIconPicker() { iconPicker = {open:false, source:'system', query:'', results:null, loading:false}; }
  async function searchIcons() {
    iconPicker.loading = true; render();
    const value = await request('search_icons', {source:iconPicker.source, query:iconPicker.query.trim()});
    iconPicker.loading = false; iconPicker.results = value?.results || []; render();
  }
  // "Choose icon": installed theme icons or the user's own images; onPick receives a result.
  function iconChooser(hasCustom, onPick, onDefault) {
    const wrap = node('div', null, 'fw-form');
    wrap.appendChild(node('div', 'Icon', 'fw-label'));
    wrap.appendChild(line(
      action(iconPicker.open ? 'Hide icons' : 'Choose icon', () => {
        iconPicker.open = !iconPicker.open;
        if (iconPicker.open && !iconPicker.results) searchIcons(); else render();
      }),
      action('Use app icon', onDefault, '', !hasCustom)));
    if (!iconPicker.open) return wrap;
    wrap.appendChild(choices('Icon source', [{id:'system',name:'Installed icons'}, {id:'files',name:'My images'}],
      iconPicker.source, value => { iconPicker.source = value; iconPicker.results = null; searchIcons(); }));
    const query = field(iconPicker.source === 'system' ? 'Search icon names' : 'Search file names', iconPicker.query);
    query.maxLength = 255;
    query.addEventListener('input', () => { iconPicker.query = query.value; });
    query.addEventListener('keydown', event => { if (event.key === 'Enter') { event.preventDefault(); searchIcons(); } });
    wrap.appendChild(line(query, action('Search', () => searchIcons())));
    wrap.appendChild(node('p', iconPicker.source === 'system'
      ? 'Icons installed by apps and themes. You can also type a full file path.'
      : 'Images in Pictures, Downloads, Desktop and Documents. You can also type a full file path.', 'fw-muted'));
    if (iconPicker.loading) { wrap.appendChild(node('p', 'Searching…', 'fw-muted')); return wrap; }
    const results = iconPicker.results || [];
    if (!results.length) { wrap.appendChild(node('p', 'No images found.', 'fw-muted')); return wrap; }
    const grid = node('div', null, 'fw-icon-results');
    for (const entry of results) {
      const option = action(null, () => onPick(entry), 'fw-icon-option', !!entry.too_large);
      option.title = entry.too_large ? entry.name + ' is too large to use' : 'Use ' + entry.name;
      option.setAttribute('aria-label', option.title);
      append(option, iconFrame(entry.name, entry.preview), node('span', entry.name));
      grid.appendChild(option);
    }
    wrap.appendChild(grid);
    return wrap;
  }
  function suppress(key) { suppressClick = {key,until:Date.now() + 700}; }
  function resolveDrop(source, element, x, y) {
    const trash = element?.closest?.('[data-fw-trash]');
    if (trash) return {element:trash, placement:'target', label:'Remove ' + source.label,
      destination:{trash:true}};
    if (source.kind === 'folder') {
      const row = element?.closest?.('[data-fw-folder]');
      const targetId = row?.dataset.fwFolder;
      if (!targetId || targetId === source.folderId) return null;
      const order = folders();
      const index = order.findIndex(folder => folder.id === targetId);
      if (index < 0) return null;
      const rect = row.getBoundingClientRect?.();
      const after = !!rect && y >= rect.top + rect.height / 2;
      const beforeId = after ? order[index + 1]?.id || null : targetId;
      if (beforeId === source.folderId) return null;
      return {element:row,placement:after ? 'after' : 'before',
        label:'Place ' + source.label + (after ? ' after ' : ' before ') + order[index].name,
        beforeFolderId:beforeId};
    }
    const tile = element?.closest?.('[data-fw-key]');
    if (tile) {
      const location = tile.dataset.fwLocation;
      const targetKey = tile.dataset.fwKey;
      if (!location || !targetKey || targetKey === source.key) return null;
      const rect = tile.getBoundingClientRect?.();
      const after = !!rect && x >= rect.left + rect.width / 2;
      const items = members(location).filter(member => member.key !== source.key);
      const index = items.findIndex(member => member.key === targetKey);
      if (index < 0) return null;
      const beforeKey = after ? items[index + 1]?.key || null : targetKey;
      return {element:tile,placement:after ? 'after' : 'before',
        label:'Place ' + source.label + (after ? ' after ' : ' before ') + items[index].label,
        destination:{folder_id:location,before_key:beforeKey}};
    }
    const zone = element?.closest?.('[data-fw-location]');
    const location = zone?.dataset.fwLocation;
    if (!location) return null;
    const row = zone.closest?.('[data-fw-folder]');
    const name = location === PANEL ? 'Panel apps' : folders().find(folder => folder.id === location)?.name;
    if (!name) return null;
    return {element:row || zone,placement:'into',label:'Move ' + source.label + ' to ' + name,
      destination:{folder_id:location,before_key:null}};
  }
  async function place(source, destination) {
    if (!destination) return;
    const result = destination.trash
      ? await request('remove_member', {folder_id:source.location,key:source.key})
      : await request('place_member', {key:source.key,...destination});
    if (result) {
      selected = null;
      if (!destination.trash && destination.folder_id !== PANEL) expandedFolder = destination.folder_id;
      render();
    }
  }
  function askRemoveFolder(folderId) { removeFolderId = folderId; render(); }
  function markDrop(resolved) {
    if (dropMarked?.element?.classList) {
      dropMarked.element.classList.remove('fw-drop-target');
      dropMarked.element.classList.remove('fw-drop-' + dropMarked.placement);
    }
    dropMarked = resolved;
    if (resolved?.element?.classList) {
      resolved.element.classList.add('fw-drop-target');
      resolved.element.classList.add('fw-drop-' + resolved.placement);
    }
    if (dragHint) dragHint.textContent = resolved?.label || 'Move over an app, folder, or Trash';
  }
  function onPointerMove(event) {
    if (!press) return;
    if (!press.dragging && Math.hypot(event.clientX - press.x, event.clientY - press.y) > 10) {
      clearTimeout(press.timer); press.dragging = true;
      if (press.entry.isConnected) press.entry.className += ' fw-dragging';
      panel.classList.add('fw-drag-active');
    }
    if (press.dragging) {
      const under = document.elementFromPoint?.(event.clientX, event.clientY);
      markDrop(resolveDrop(press, under, event.clientX, event.clientY));
    }
  }
  function onPointerUp(event) {
    if (!press) return;
    const state = press; press = null; clearTimeout(state.timer);
    // Hit-test while the trash is visible; hiding it first makes elementFromPoint miss it.
    const target = state.dragging ? document.elementFromPoint?.(event.clientX, event.clientY) || event.target : null;
    const drop = state.dragging ? resolveDrop(state, target, event.clientX, event.clientY) : null;
    markDrop(null); panel.classList.remove('fw-drag-active');
    state.entry.className = state.entry.className.replace(' fw-dragging', '');
    if (state.dragging) {
      suppress(state.kind === 'folder' ? 'folder:' + state.folderId : state.key);
      if (state.kind === 'folder') {
        if (drop?.destination?.trash) askRemoveFolder(state.folderId);
        else if (drop?.beforeFolderId !== undefined)
          request('reorder_folder', {folder_id:state.folderId,before_folder_id:drop.beforeFolderId});
      }
      else place(state, drop?.destination);
    } else if (state.held) suppress(state.key);
  }
  function onPointerCancel() {
    markDrop(null);
    panel.classList.remove('fw-drag-active');
    if (press) {
      clearTimeout(press.timer);
      press.entry.className = press.entry.className.replace(' fw-dragging', '');
    }
    press = null;
  }
  function launchables() {
    // Launch-menu programs stay launchable while closed; running windows only while open.
    const map = new Map((snapshot.candidates || []).map(c => [c.key,c]));
    for (const p of snapshot.programs || []) map.set(p.key, p);
    return map;
  }
  function running(key) { return Number((snapshot.running || {})[key]) || 0; }
  function renderMembers(location) {
    const grid = node('div', null, 'fw-grid' + (layoutUnlocked ? ' fw-unlocked' : ''));
    grid.dataset.fwLocation = location;
    const candidates = launchables();
    const items = members(location);
    for (const member of items) {
      const candidate = candidates.get(member.key);
      const entry = node('div', null, 'fw-tile' + (selected?.key === member.key ? ' fw-selected' : ''));
      entry.dataset.fwKey = member.key; entry.dataset.fwLocation = location;
      entry.draggable = false;
      const launch = action(null, event => {
        if (!candidate) return;
        if (suppressClick?.key === member.key && Date.now() < suppressClick.until) {
          suppressClick = null; event?.preventDefault?.(); return;
        }
        request('activate_member', {folder_id:location,key:member.key});
      }, 'fw-tile-button', !candidate && !layoutUnlocked);
      launch.title = candidate ? 'Open ' + member.label : member.label + ' is unavailable';
      launch.setAttribute('aria-label', launch.title);
      append(launch, iconFrame(member.label, memberIcon(member, candidate)), node('span', member.label, 'fw-tile-name'));
      const open = member.key.startsWith('program:') ? running(member.key) : 0;
      if (open) {
        launch.appendChild(node('span', null, 'fw-running'));
        if (open > 1) launch.appendChild(node('span', String(open), 'fw-count'));
        launch.title = 'Show ' + member.label + (open > 1 ? ' (' + open + ' windows open)' : '');
        launch.setAttribute('aria-label', launch.title);
      }
      entry.appendChild(launch);
      if (open) {
        // Steam's own Close for the app's windows, as on its taskbar item.
        entry.appendChild(iconAction('close', 'Close ' + member.label, () => {
          request('close_member', {folder_id:location,key:member.key});
        }, 'fw-tile-close'));
      }
      if (layoutUnlocked) {
        entry.addEventListener('pointerdown', event => {
          if (event.target?.closest?.('.fw-tile-edit') || event.target?.closest?.('.fw-tile-close') ||
              event.button > 0) return;
          onPointerCancel();
          press = {kind:'member',location,key:member.key,label:member.label,
            x:event.clientX,y:event.clientY,entry,dragging:false,held:false,
            timer:setTimeout(() => {
              if (!press || press.key !== member.key || press.dragging) return;
              press.held = true; selected = {location,key:member.key}; suppress(member.key); render();
            }, 500)};
        });
        // Pointer events only: HTML5 drag is cancelled by Qt's offscreen platform.
        entry.addEventListener('dragstart', event => event.preventDefault());
        // Unlocked: every tile offers its name and icon for editing.
        entry.appendChild(iconAction('pencil', 'Edit ' + member.label, () => {
          edit = {location,key:member.key}; editName = member.label; resetIconPicker(); page = 'edit'; render();
        }, 'fw-tile-edit'));
      }
      grid.appendChild(entry);
    }
    if (!items.length) grid.appendChild(node('p',
      location === PANEL ? 'No panel apps yet.' : 'This folder is empty.', 'fw-muted'));
    return grid;
  }
  function renderHome() {
    content.appendChild(node('div', 'Panel apps', 'fw-section'));
    content.appendChild(renderMembers(PANEL));
    content.appendChild(node('div', 'Folders', 'fw-section'));
    for (const folder of folders()) {
      const expanded = expandedFolder === folder.id;
      const button = action(null, event => {
          if (suppressClick?.key === 'folder:' + folder.id && Date.now() < suppressClick.until) {
            suppressClick = null; event?.preventDefault?.(); return;
          }
          expandedFolder = expanded ? '' : folder.id; render();
        }, 'fw-folder', false, 'tab');
      append(button, node('span', expanded ? '▾' : '▸'), node('span', folder.name, 'fw-folder-name'),
        node('span', String(folder.members.length), 'fw-folder-count'));
      button.setAttribute('aria-label', `${folder.name}, ${folder.members.length} items`);
      button.setAttribute('aria-expanded', String(expanded));
      button.dataset.fwLocation = folder.id;
      const row = node('div', null, 'fw-folder-row' + (layoutUnlocked ? ' fw-unlocked' : ''));
      row.dataset.fwFolder = folder.id; row.dataset.fwLocation = folder.id;
      if (layoutUnlocked) {
        button.title = 'Tap to expand; drag to reorder ' + folder.name;
        button.addEventListener('pointerdown', event => {
          if (event.button > 0) return;
          onPointerCancel();
          press = {kind:'folder',folderId:folder.id,label:folder.name,x:event.clientX,y:event.clientY,
            entry:row,dragging:false,held:false,timer:0};
        });
        button.addEventListener('dragstart', event => event.preventDefault());
      }
      row.appendChild(button);
      if (layoutUnlocked) row.appendChild(iconAction('gear', 'Folder settings for ' + folder.name, () => {
        folderEditId = folder.id; page = 'folder_edit'; render();
      }, 'fw-folder-gear'));
      content.appendChild(row);
      if (expanded) content.appendChild(append(node('div', null, 'fw-foldout'), renderMembers(folder.id)));
    }
    if (!folders().length) content.appendChild(node('p', 'No folders yet. Use + to create one.', 'fw-muted'));
    if (layoutUnlocked) {
      dragHint = node('div', 'Move over an app, folder, or Trash', 'fw-drag-hint');
      dragHint.setAttribute('role', 'status');
      panel.appendChild(dragHint);
      const trash = node('div', null, 'fw-trash-zone');
      trash.dataset.fwTrash = '1';
      trash.setAttribute('aria-label', 'Remove app or folder from FrameWork');
      append(trash, glyph('trash'), node('span', 'Trash'));
      panel.appendChild(trash);
    } else dragHint = null;
  }
  function availableCandidates() {
    const assigned = new Set([...members(PANEL), ...folders().flatMap(f => f.members)].map(m => m.key));
    const aliased = new Set(Object.keys(snapshot.aliases || {}));
    const ignored = new Set((dock().ignored_apps || []).map(item => item.key));
    return [...(snapshot.programs || []),
      ...(snapshot.candidates || []).filter(c => !aliased.has(c.key))]
      .filter(c => !assigned.has(c.key) && !ignored.has(c.key));
  }
  function renderAdd() {
    content.appendChild(choices('Add type', [{id:'app',name:'App'}, {id:'folder',name:'Folder'}],
      addMode, value => { addMode = value; render(); }));
    if (addMode === 'folder') {
      const form = node('div', null, 'fw-form');
      const name = field('Folder name', newFolderName); name.maxLength = 42;
      name.addEventListener('input', () => { newFolderName = name.value; });
      append(form, append(node('label', 'Folder name'), name),
        action('Create folder', async () => {
          const result = await request('create_folder', {name:newFolderName.trim()});
          if (result) { expandedFolder = folders().at(-1)?.id || ''; newFolderName = '';
            page = 'home'; render(); }
        }, 'fw-primary'));
      content.appendChild(form);
      return;
    }
    const available = availableCandidates();
    if (!available.some(c => c.key === addChoice)) addChoice = '';
    const form = node('div', null, 'fw-form');
    const candidate = available.find(c => c.key === addChoice);
    form.appendChild(node('div', 'App', 'fw-label'));
    if (available.length) form.appendChild(appPicker(available, addChoice,
      value => { addChoice = value; render(); }));
    else form.appendChild(node('p', 'No unassigned apps were found.', 'fw-muted'));
    append(form, node('div', 'Place in', 'fw-label'),
      locationSelect(addDestination, value => { addDestination = value; render(); }));
    const name = field('Optional display name', addName);
    name.addEventListener('input', () => { addName = name.value; });
    append(form, append(node('label', 'Display name (optional)'), name));
    if (candidate) {
      form.appendChild(append(node('div', null, 'fw-preview'),
        iconFrame(addName.trim() || candidate.label, addIcon?.preview || candidate.icon),
        node('span', addIcon ? 'Custom icon: ' + addIcon.name : 'App icon')));
      form.appendChild(iconChooser(!!addIcon, entry => { addIcon = entry; iconPicker.open = false; render(); },
        () => { addIcon = null; render(); }));
    }
    form.appendChild(action('Add app', async () => {
      if (!addChoice) return;
      const result = await request('add_member', {folder_id:addDestination,key:addChoice,
        ...(addName.trim() ? {name:addName.trim()} : {}), ...(addIcon ? {icon_path:addIcon.path} : {})});
      if (result) { page = 'home'; addName = ''; addIcon = null; resetIconPicker();
        if (addDestination !== PANEL) expandedFolder = addDestination; render(); }
    }, 'fw-primary', !candidate));
    content.appendChild(form);
  }
  function renderEdit() {
    const member = members(edit?.location).find(m => m.key === edit?.key);
    if (!member) { page = 'home'; edit = null; renderHome(); return; }
    const candidate = launchables().get(member.key);
    content.appendChild(append(node('div', null, 'fw-preview'),
      iconFrame(member.label, memberIcon(member, candidate)), node('span', member.label)));
    const input = field('Display name', editName); input.addEventListener('input', () => { editName = input.value; });
    append(content, append(node('label', 'Display name', 'fw-form'), input));
    content.appendChild(line(action('Save name', async () => {
      const result = await request('rename_member', {folder_id:edit.location,key:edit.key,name:editName.trim()});
      if (result) { page = 'home'; edit = null; render(); }
    }, 'fw-primary')));
    const setIcon = async path => {
      const result = await request('set_member_icon', {folder_id:edit.location,key:edit.key,path});
      if (result) { iconPicker.open = false; render(); }
    };
    content.appendChild(iconChooser(!!member.icon, entry => setIcon(entry.path), () => setIcon('')));
    content.appendChild(line(action('Remove from FrameWork', async () => {
      const result = await request('remove_member', {folder_id:edit.location,key:edit.key});
      if (result) { page = 'home'; edit = null; selected = null; render(); }
    }, 'fw-danger')));
  }
  function renderFolderEdit() {
    const folder = folders().find(f => f.id === folderEditId);
    if (!folder) { page = 'home'; renderHome(); return; }
    const form = node('div', null, 'fw-form');
    const name = field('Folder name', folder.name); name.maxLength = 42;
    append(form, append(node('label', 'Folder name'), name),
      action('Save name', async () => {
        const result = await request('rename_folder', {folder_id:folder.id,name:name.value.trim()});
        if (result) { folderEditId = ''; page = 'home'; render(); }
      }, 'fw-primary'));
    append(form, action('Remove Folder', () => askRemoveFolder(folder.id), 'fw-danger'));
    content.appendChild(form);
  }
  function coolingLive(status) {
    const live = status.framework_controller && status.controller_mode === 'custom';
    const stock = (status.stock_control || (status.framework_controller && status.controller_mode === 'stock'));
    const healthy = (live || stock) && status.fan_alarm === 0;
    const banner = node('div', null, 'fw-cooling-status' + (healthy ? '' : ' fw-alert'));
    append(banner, node('span', null, 'fw-cooling-dot'),
      node('span', healthy ? live ? 'FrameWork Cooling is active' : 'Stock cooling is active' :
        'Check the fan controller'));
    const grid = node('div', null, 'fw-cooling-grid');
    function card(value, label) {
      return append(node('div', null, 'fw-cooling-card'),
        node('span', value, 'fw-cooling-value'), node('span', label, 'fw-cooling-label'));
    }
    append(grid,
      card(status.rpm_estimate == null ? '—' : '≈' + status.rpm_estimate.toLocaleString() + ' RPM', 'Fan speed'),
      card(status.hottest ? status.hottest.celsius.toFixed(1) + ' °C' : '—', 'Hottest sampled CPU/GPU'),
      card(status.pwm == null ? '—' : fanPercent(status.pwm, status.pwm_max || 98), 'Fan output setting'),
      card(status.fan_alarm == null ? '—' : status.fan_alarm === 0 ? 'Clear' : 'Alarm', 'Fan alarm'));
    return [banner, grid];
  }
  function coolingDetail(status) {
    const selected = coolingConfig().profile || 'stock';
    if (selected !== 'stock' && !status.framework_controller)
      return 'Profile saved. Install the Cooling controller to apply it; stock cooling remains active.';
    return status.controller_detail ||
      'Live readings refresh every few seconds. Fan output is a percentage of the maximum controller setting; actual RPM may differ.';
  }
  function renderCooling() {
    const status = coolingStatus;
    if (!status) {
      content.appendChild(node('p', 'Reading fan and temperature sensors…', 'fw-muted'));
      return;
    }
    if (status.error) {
      content.appendChild(node('p', status.error, 'fw-error'));
      return;
    }
    coolingLiveElement = node('div', null, 'fw-cooling-live');
    coolingLiveElement.replaceChildren(...coolingLive(status));
    content.appendChild(coolingLiveElement);
    const profiles = [['stock','Stock'],['quiet','Quiet'],['balanced','Balanced'],
      ['performance','Performance'],['full','Full'],['custom','Custom']];
    const selected = coolingConfig().profile || 'stock';
    const profileBox = node('div', null, 'fw-cooling-profile');
    const selectedLabel = profiles.find(([id]) => id === selected)?.[1] || 'Stock';
    const toggle = action('Profile: ' + selectedLabel + '  ▾', () => {
      coolingPickerOpen = !coolingPickerOpen; render();
    }, 'fw-cooling-profile-toggle');
    toggle.setAttribute('aria-label', 'Choose Cooling profile');
    toggle.setAttribute('aria-expanded', String(coolingPickerOpen));
    profileBox.appendChild(toggle);
    if (coolingPickerOpen) {
      const list = node('div', null, 'fw-picker-list');
      for (const [id, label] of profiles) {
        const option = action(label, () => {
          coolingPickerOpen = false;
          request('set_cooling_profile', {profile:id});
        }, 'fw-picker-option');
        option.setAttribute('aria-selected', String(id === selected));
        list.appendChild(option);
      }
      profileBox.appendChild(list);
    }
    content.appendChild(profileBox);
    coolingDetailElement = node('p', coolingDetail(status), 'fw-muted');
    content.appendChild(coolingDetailElement);
    if (selected === 'custom') renderCoolingCurve();
  }
  function renderCoolingCurve() {
    if (!coolingDraft || !coolingDirty)
      coolingDraft = (coolingConfig().custom_curve || [[40,30],[55,40],[70,58],[80,80],[90,98]])
        .map(point => [...point]);
    content.appendChild(node('div', 'Custom fan output (% of max)', 'fw-section'));
    const plot = svgNode('svg', {viewBox:'0 0 320 98',class:'fw-curve-preview',
      role:'img','aria-label':'Custom fan speed curve'});
    const graph = svgNode('polyline', {fill:'none',stroke:'var(--fw-accent)',
      'stroke-width':4,'stroke-linecap':'round','stroke-linejoin':'round'});
    plot.appendChild(graph); content.appendChild(plot);
    const updateGraph = () => graph.setAttribute('points', coolingDraft.map(([temp,pwm]) =>
      `${12 + (temp - 40) * 5.9},${83 - (pwm - 30)}`).join(' '));
    updateGraph();
    coolingDraft.forEach((point, index) => {
      const row = node('div', null, 'fw-curve-row');
      const value = node('span', fanPercent(point[1]), 'fw-curve-pwm');
      const floor = index === 3 ? 78 : index === 4 ? 98 : index ? coolingDraft[index - 1][1] : 30;
      const ceiling = index === 4 ? 98 : index < 4 ? coolingDraft[index + 1][1] : 98;
      const step = (delta) => {
        point[1] = Math.max(floor, Math.min(ceiling, point[1] + delta));
        coolingDirty = true; value.textContent = fanPercent(point[1]); updateGraph(); render();
      };
      const down = action('−', () => step(-1), 'fw-curve-step');
      const up = action('+', () => step(1), 'fw-curve-step');
      down.disabled = point[1] <= floor; up.disabled = point[1] >= ceiling;
      down.setAttribute('aria-label', `Decrease fan output at ${point[0]} degrees`);
      up.setAttribute('aria-label', `Increase fan output at ${point[0]} degrees`);
      append(content, append(row, node('span', `${point[0]} °C`, 'fw-curve-temp'), down,
        value, up));
    });
    content.appendChild(node('p', 'Available output: 31–100%. At 80 °C the minimum is 80%; at 90 °C it is 100%. Charging keeps at least 41%.', 'fw-muted'));
    const save = action('Save curve', async () => {
      const result = await request('set_cooling_curve', {points:coolingDraft});
      if (result) { coolingDirty = false; coolingDraft = null; render(); }
    }, 'fw-primary');
    save.disabled = !coolingDirty;
    content.appendChild(line(save));
  }
  function diagnosticCards(status) {
    if (!status) return [node('p', 'Reading system and connection state…', 'fw-muted')];
    if (status.error) return [node('p', status.error, 'fw-error')];
    const cells = [];
    const value = (number, suffix = '') => number == null ? 'Unavailable' : `${number}${suffix}`;
    const card = (title, id, rows) => {
      const box = node('section', null, 'fw-diagnostic-card');
      box.dataset.fwComponent = id;
      box.appendChild(node('div', title, 'fw-diagnostic-title'));
      for (const [label, reading] of rows) box.appendChild(append(node('div', null, 'fw-diagnostic-row'),
        node('span', label), node('span', reading)));
      return box;
    };
    const sys = status.system || {}, net = status.connection || {};
    const battery = sys.battery || {}, gpu = sys.gpu || {}, memory = sys.memory || {};
    const storage = sys.storage || {}, systemStorage = sys.system_storage || {};
    const fan = sys.fan || {}, wifi = net.wifi || {}, bridge = net.framework || {};
    const stream = net.stream_telemetry && typeof net.stream_telemetry === 'object' ? net.stream_telemetry : {};
    cells.push(card('System Status', 'framework.status', [
      ['Battery', battery.percent == null ? 'Unavailable' : `${battery.percent}% · ${battery.state}`],
      ['CPU load', sys.cpu_percent == null ? 'Waiting for next reading' : `${sys.cpu_percent}%`],
      ['GPU load', value(gpu.percent, '%')],
      ['Memory used', memory.used_mib == null ? 'Unavailable' : `${memory.used_mib} / ${memory.total_mib} MiB`],
      ['System disk free', systemStorage.free_gib == null ? 'Unavailable' : `${systemStorage.free_gib} / ${systemStorage.total_gib} GiB`],
      ['User disk free', storage.free_gib == null ? 'Unavailable' : `${storage.free_gib} / ${storage.total_gib} GiB`],
      ['Hottest CPU/GPU', value(sys.temperature_c, ' °C')],
      ['Fan speed', value(fan.rpm, ' RPM')],
      ['Fan output', value(fan.output_percent, '%')],
      ['Fan alarm', fan.alarm == null ? 'Unavailable' : fan.alarm ? 'Alarm' : 'Clear'],
    ]));
    cells.push(node('p', `Sources: power_supply, /proc, ${gpu.source || 'GPU load unavailable'}, ${systemStorage.source || 'system filesystem'}, ${storage.source || 'user filesystem'}, ${sys.temperature_source || 'thermal sensors'}, fan hwmon.`, 'fw-muted'));
    const streamLinks = Array.isArray(stream.links) ? stream.links : [];
    const streamLink = name => streamLinks.find(link => link.name === name);
    const streamConnection = name => {
      const link = streamLink(name);
      return link ? link.connected ? 'Connected' : 'Disconnected' : 'Unavailable';
    };
    cells.push(card('Connection', 'framework.connection', [
      ['Network route', net.interface ? `${net.interface} → ${net.gateway || 'gateway unavailable'}` : 'Unavailable'],
      ['System Wi-Fi', wifi.connected == null ? 'Unavailable' : wifi.connected ? 'Connected' : 'Disconnected'],
      ['Signal', value(wifi.signal_dbm, ' dBm')],
      ['Frequency', value(wifi.frequency_mhz, ' MHz')],
      ['Link rate', wifi.rx_mbps == null || wifi.tx_mbps == null ? 'Unavailable' :
        `RX ${wifi.rx_mbps} / TX ${wifi.tx_mbps} Mbit/s`],
      ['Wireless Adapter', streamConnection('Wireless Adapter')],
      ['Wi-Fi Connection', streamConnection('Wi-Fi Connection')],
      ['Steam Dashboard', bridge.dashboard ? 'Connected' : 'Disconnected'],
      ['FrameWork taskbar', bridge.taskbar ? 'Connected' : 'Disconnected'],
    ]));
    cells.push(node('p', 'Sources: local route, network sysfs, iw link, FrameWork Steam UI bridges. Link rate is Wi-Fi association speed, not stream throughput.', 'fw-muted'));
    const streamRows = [];
    if (stream.state === 'live') streamRows.push(['Reading', 'Live from SteamVR']);
    else if (stream.state === 'last_seen' && stream.observed_at != null)
      streamRows.push(['Reading', `Last shown ${Math.max(0, status.sampled_at - stream.observed_at)}s ago`]);
    else streamRows.push(['Reading', 'Waiting for Steam streaming status']);
    for (const link of streamLinks) {
      streamRows.push([`${link.name} quality`, link.quality || 'Unavailable']);
      streamRows.push([`${link.name} packet loss`, value(link.packet_loss_percent, '%')]);
      streamRows.push([`${link.name} ping`, value(link.ping_ms, ' ms')]);
    }
    cells.push(card('PC Streaming', 'framework.connection.stream', streamRows));
    cells.push(node('p', 'Source: SteamVR streaming status. Values update while Diagnostics is open; a recent reading is labeled with its age.', 'fw-muted'));
    cells.push(node('p', `Updated ${new Date(status.sampled_at * 1000).toLocaleTimeString()} · Refreshes while this page is open.`, 'fw-muted'));
    return cells;
  }
  function renderDiagnostics() {
    diagnosticsElement = node('div', null, 'fw-diagnostic-content');
    diagnosticsElement.replaceChildren(...diagnosticCards(diagnosticsStatus));
    content.appendChild(diagnosticsElement);
  }
  function renderTweaks() {
    content.appendChild(node('div', 'PC Desktop', 'fw-section'));
    const status = tweaksStatus;
    if (!status) { content.appendChild(node('p', 'Checking the PC…', 'fw-muted')); return; }
    if (status.paired === false) {
      append(content, node('p', 'Steam on a Linux PC can leave the PC Desktop black after quickly ' +
        'restarting its desktop capture. The FrameWork PC companion watches for this and can fix it.'),
        node('p', 'On the streaming PC, run this from the FrameWork folder:', 'fw-muted'),
        node('p', 'bash pc/install-pc.sh steamos@frame', 'fw-code'));
      return;
    }
    if (status.error && !status.status) {
      append(content, append(node('div', null, 'fw-cooling-status fw-alert'),
        node('span', null, 'fw-cooling-dot'), node('span', 'PC companion unreachable')),
        node('p', status.error, 'fw-muted'),
        node('p', 'Make sure the PC is streaming to the Frame and its firewall allows TCP 47621.', 'fw-muted'));
      return;
    }
    const pc = status.status, capture = pc.capture || {}, repair = pc.repair || {};
    const stuck = capture.state === 'stuck';
    const restarting = repair.state === 'restarting';
    const text = restarting ? 'Restarting Steam on the PC… ' + (repair.message || '') :
      stuck ? 'PC Desktop capture is stuck' :
      !pc.steam?.running ? 'Steam is not running on the PC' :
      capture.state === 'streaming' ? 'PC Desktop capture is running' :
      capture.state === 'starting' ? 'PC Desktop capture is starting' : 'PC Desktop capture is ready';
    content.appendChild(append(node('div', null, 'fw-cooling-status' + (stuck || repair.state === 'failed' ? ' fw-alert' : '')),
      node('span', null, 'fw-cooling-dot'), node('span', text)));
    if (repair.state === 'failed') content.appendChild(node('p', 'Restart failed: ' + (repair.message || ''), 'fw-error'));
    if (stuck && !restarting) {
      append(content, node('p', (capture.reason || 'Steam stopped capturing the desktop') +
        '. Steam has to restart to recover. This closes Steam and SteamVR on the PC, starts them again, ' +
        'and briefly drops the VR Link connection.', 'fw-muted'));
      content.appendChild(repairConfirm
        ? line(action('Cancel', () => { repairConfirm = false; render(); }),
            action('Restart Steam', () => { repairConfirm = false; tweakAction('repair_pc_desktop', {confirm:true}); }, 'fw-danger'))
        : line(action('Restart Steam on PC', () => { repairConfirm = true; render(); }, 'fw-primary')));
    }
    content.appendChild(node('div', 'Prevention', 'fw-section'));
    const focus = node('input'); focus.type = 'checkbox'; focus.checked = !!pc.prevention?.installed;
    focus.setAttribute('aria-label', 'Keep SteamVR Status from taking focus');
    focus.addEventListener('change', () => { focus.disabled = true; tweakAction('set_desktop_fix', {enabled:focus.checked}); });
    append(content, append(node('label', null, 'fw-row'), focus, node('span', 'Keep SteamVR Status from taking focus')),
      node('p', 'SteamVR Status taking focus on the PC is the most common trigger. This adds a KDE window ' +
        'rule on the PC; switching quickly away from and back to PC Desktop can still trigger it.', 'fw-muted'));
    const hangs = capture.hangs_detected || 0;
    content.appendChild(node('p', hangs ? `Stuck captures in Steam's current log: ${hangs}, last on ` +
      new Date(capture.last_hang * 1000).toLocaleString() : "No stuck captures in Steam's current log.", 'fw-muted'));
  }
  function renderSettings() {
    if (snapshot.recovered) content.appendChild(node('p',
      'Configuration recovery: check saved content before changing settings.', 'fw-error'));
    content.appendChild(node('div', 'Modules', 'fw-section'));
    for (const [id, label, enabled] of [
      ['dock_folders', 'Apps', appsEnabled()],
      ['cooling', 'Cooling', coolingEnabled()],
      ['diagnostics', 'Diagnostics', diagnosticsEnabled()],
      ['tweaks', 'Tweaks', tweaksEnabled()],
    ]) {
      const toggle = node('input'); toggle.type = 'checkbox'; toggle.checked = enabled;
      toggle.setAttribute('aria-label', `Enable ${label} module`);
      toggle.addEventListener('change', () => {
        toggle.disabled = true;
        request('set_module_enabled', {module_id:id,enabled:toggle.checked});
      });
      append(content, append(node('label', null, 'fw-row'), toggle, node('span', label)));
    }
    content.appendChild(node('div', 'Consolidation', 'fw-section'));
    const checkbox = node('input'); checkbox.type = 'checkbox'; checkbox.checked = !!dock().hide_grouped_icons;
    checkbox.setAttribute('aria-label', 'Hide assigned original icons');
    checkbox.addEventListener('change', () => { const enabled = checkbox.checked; checkbox.disabled = true;
      request('set_consolidation', {enabled}); });
    append(content, append(node('label', null, 'fw-row'), checkbox,
      node('span', 'Hide original icons for assigned apps')));
    content.appendChild(node('div', 'Interface', 'fw-section'));
    const sounds = node('input'); sounds.type = 'checkbox';
    sounds.checked = dock().sound_enabled !== false;
    sounds.setAttribute('aria-label', 'Interface sounds');
    sounds.addEventListener('change', async () => {
      const enabled = sounds.checked;
      sounds.disabled = true;
      const result = await request('set_sounds', {enabled});
      if (result && enabled) playSound('tab');
    });
    append(content, append(node('label', null, 'fw-row'), sounds,
      node('span', 'Interface Sounds')));
    if (window.frameworkPanel) {
      const native = window.frameworkPanel;
      content.appendChild(node('div', 'Panel size and position', 'fw-section'));
      const textRow = node('div', null, 'fw-compact-row');
      const textLabel = node('span', 'Text Size', 'fw-grow');
      const down = action('↓', () => native.zoom(0.9), 'fw-compact');
      const up = action('↑', () => native.zoom(1.1), 'fw-compact');
      down.setAttribute('aria-label', 'Decrease text size'); up.setAttribute('aria-label', 'Increase text size');
      append(content, append(textRow, textLabel, down, up));
      content.appendChild(line(action('Reset Panel', () => native.reset())));
    }
    const exit = action('Exit FrameWork', () => { exitConfirm = true; render(); }, 'fw-danger');
    content.appendChild(line(exit));
    const ignored = dock().ignored_apps || [];
    const ignoredCard = node('div', null, 'fw-ignored-card');
    const toggle = action(null, () => { ignoredOpen = !ignoredOpen; render(); }, 'fw-ignored-toggle');
    toggle.setAttribute('aria-label', 'Ignored Apps');
    toggle.setAttribute('aria-expanded', String(ignoredOpen));
    append(toggle, node('span', `Ignored Apps (${ignored.length})`), node('span', ignoredOpen ? '▴' : '▾'));
    ignoredCard.appendChild(toggle);
    if (ignoredOpen) {
      const body = node('div', null, 'fw-ignored-body');
      if (!ignored.length) body.appendChild(node('p', 'No ignored apps.', 'fw-muted'));
      for (const item of ignored) {
        const restore = action('Restore', async () => { await request('restore_app', {key:item.key}); }, 'fw-restore');
        restore.setAttribute('aria-label', 'Restore ' + item.label);
        body.appendChild(append(node('div', null, 'fw-ignored-row'), node('span', item.label), restore));
      }
      ignoredCard.appendChild(body);
    }
    content.appendChild(ignoredCard);
    if (exitConfirm) {
      const backdrop = node('div', null, 'fw-confirm-backdrop');
      const confirm = node('div', null, 'fw-confirm');
      confirm.setAttribute('role', 'alertdialog'); confirm.setAttribute('aria-label', 'Exit FrameWork?');
      append(confirm, node('p', 'Close FrameWork until the next login or manual start?'),
        line(action('Cancel', () => { exitConfirm = false; render(); }),
          action('Exit', async () => { await request('exit_framework'); }, 'fw-danger')));
      panel.appendChild(append(backdrop, confirm));
    }
    content.appendChild(node('p', 'FrameWork 1.0.13', 'fw-muted'));
  }
  function render() {
    panel.style.display = visible ? 'flex' : 'none';
    if (!visible) return;
    const scroll = renderedPage === page ? content?.scrollTop || 0 : 0;
    const pickerScroll = pickerListElement?.scrollTop || 0;
    panel.replaceChildren();
    coolingLiveElement = null; coolingDetailElement = null; diagnosticsElement = null; pickerListElement = null;
    content = node('div', null, 'fw-content');
    renderedPage = page;
    panel.appendChild(content);
    const rail = node('nav', null, 'fw-rail');
    rail.setAttribute('aria-label', 'FrameWork sections');
    const appsTab = appsEnabled() ? iconAction('apps', 'Apps', () => {
      page = 'home'; error = ''; appPickerOpen = false; locationOpen = false; render();
    }, 'fw-rail-tab' + (['home','add','edit','folder_edit'].includes(page) ? ' fw-active' : ''), 'tab') : null;
    appsTab?.setAttribute('aria-current', ['home','add','edit','folder_edit'].includes(page) ? 'page' : 'false');
    const coolingTab = coolingEnabled() ? iconAction('fan', 'Cooling', () => {
      page = 'cooling'; error = ''; render(); refreshCooling();
    }, 'fw-rail-tab' + (page === 'cooling' ? ' fw-active' : ''), 'tab') : null;
    coolingTab?.setAttribute('aria-current', page === 'cooling' ? 'page' : 'false');
    const diagnosticsTab = diagnosticsEnabled() ? iconAction('heartbeat', 'Diagnostics', () => {
      page = 'diagnostics'; error = ''; render(); refreshDiagnostics();
    }, 'fw-rail-tab' + (page === 'diagnostics' ? ' fw-active' : ''), 'tab') : null;
    diagnosticsTab?.setAttribute('aria-current', page === 'diagnostics' ? 'page' : 'false');
    const tweaksTab = tweaksEnabled() ? iconAction('wrench', pcStuck() ? 'Tweaks: PC Desktop needs attention' : 'Tweaks', () => {
      page = 'tweaks'; error = ''; repairConfirm = false; render(); refreshTweaks();
    }, 'fw-rail-tab' + (page === 'tweaks' ? ' fw-active' : '') + (pcStuck() ? ' fw-attention' : ''), 'tab') : null;
    tweaksTab?.setAttribute('aria-current', page === 'tweaks' ? 'page' : 'false');
    const settingsTab = iconAction('gear', 'FrameWork settings', () => {
      page = 'manage'; error = ''; exitConfirm = false; render();
    }, 'fw-rail-tab fw-rail-bottom' + (page === 'manage' ? ' fw-active' : ''), 'tab');
    settingsTab.setAttribute('aria-current', page === 'manage' ? 'page' : 'false');
    append(rail, ...(appsTab ? [appsTab] : []), ...(coolingTab ? [coolingTab] : []),
      ...(diagnosticsTab ? [diagnosticsTab] : []), ...(tweaksTab ? [tweaksTab] : []), settingsTab);
    panel.appendChild(rail);
    const header = node('div', null, 'fw-head');
    const title = node('span', page === 'manage' ? 'Settings' : page === 'cooling' ? 'Fan Control' :
      page === 'diagnostics' ? 'Diagnostics' : page === 'tweaks' ? 'Tweaks' :
      page === 'add' ? 'Add' : page === 'edit' ? 'Customize app' :
        page === 'folder_edit' ? 'Folder settings' : '', 'fw-head-title');
    const appPage = ['home','add','edit','folder_edit'].includes(page);
    const back = appPage && page !== 'home' ? iconAction('back', 'Back to Apps', () => { page = 'home'; render(); }, '', 'tab') : null;
    const lock = iconAction(layoutUnlocked ? 'unlock' : 'lock',
      layoutUnlocked ? 'Lock layout' : 'Unlock layout', () => {
        layoutUnlocked = !layoutUnlocked; selected = null; render();
      });
    lock.classList.add('fw-state');
    if (!layoutUnlocked) lock.classList.add('fw-on');
    lock.setAttribute('aria-pressed', String(!layoutUnlocked));
    // Native panel only: dock beside the selected window (|<-); lit while attached.
    const native = window.frameworkPanel;
    const attach = native ? iconAction('attach', native.attached ? 'Detach from the active window' :
      'Attach to the active window', () => native.attach(!native.attached)) : null;
    attach?.setAttribute('aria-pressed', String(!!native?.attached));
    attach?.classList.add('fw-state');
    if (native?.attached) attach?.classList.add('fw-on');
    const add = iconAction('plus', 'Add app or folder', () => { page = 'add'; addMode = 'app'; addChoice = ''; addName = ''; addIcon = null; resetIconPicker(); error = ''; appPickerOpen = false; locationOpen = false; render(); }, 'fw-tab' + (page === 'add' ? ' fw-active' : ''), 'tab');
    const close = iconAction('close', 'Close FrameWork', hide, '', 'close');
    append(header, ...(back ? [back] : []), title, ...(attach ? [attach] : []),
      ...(appPage ? [lock, add] : []), close);
    content.appendChild(header);
    if (error) content.appendChild(node('p', error, 'fw-error'));
    if (pcStuck() && page !== 'tweaks') content.appendChild(append(node('div', null, 'fw-cooling-status fw-alert'),
      node('span', null, 'fw-cooling-dot'), node('span', 'PC Desktop capture is stuck', 'fw-grow'),
      action('Fix', () => { page = 'tweaks'; error = ''; render(); refreshTweaks(); }, 'fw-compact')));
    if (!snapshot) { content.appendChild(node('p', 'Connecting to FrameWork…')); return; }
    if (page === 'manage') renderSettings();
    else if (page === 'cooling') renderCooling();
    else if (page === 'diagnostics') renderDiagnostics();
    else if (page === 'tweaks') renderTweaks();
    else if (page === 'add') renderAdd();
    else if (page === 'edit') renderEdit();
    else if (page === 'folder_edit') renderFolderEdit();
    else renderHome();
    if (removeFolderId) {
      const folder = folders().find(f => f.id === removeFolderId);
      if (folder) {
        const backdrop = node('div', null, 'fw-confirm-backdrop');
        const confirm = node('div', null, 'fw-confirm');
        confirm.setAttribute('role', 'alertdialog');
        confirm.setAttribute('aria-label', 'Remove folder ' + folder.name + '?');
        append(confirm, node('p', 'Remove ' + folder.name + ' and its ' + folder.members.length +
          ' app' + (folder.members.length === 1 ? '' : 's') + ' from FrameWork? Original icons will be restored.'),
          line(action('Cancel', () => { removeFolderId = ''; render(); }),
            action('Remove Folder', async () => {
              const id = removeFolderId;
              const result = await request('delete_folder', {folder_id:id});
              if (result) { removeFolderId = ''; folderEditId = ''; expandedFolder = ''; page = 'home'; render(); }
            }, 'fw-danger')));
        panel.appendChild(append(backdrop, confirm));
      }
    }
    content.scrollTop = scroll;
    if (pickerListElement) pickerListElement.scrollTop = pickerScroll;
  }
  function dispose() {
    if (stopped) return;
    stopped = true; clearInterval(watchdog); clearInterval(coolingPoll); clearInterval(diagnosticsPoll); clearInterval(tweaksPoll);
    onPointerCancel(); markDrop(null);
    callbacks.forEach(cb => cb({ok:false,error:'unloaded'})); callbacks.clear();
    document.removeEventListener?.('visibilitychange', onVisibilityChange);
    document.removeEventListener?.('pointermove', onPointerMove);
    document.removeEventListener?.('pointerup', onPointerUp);
    document.removeEventListener?.('pointercancel', onPointerCancel);
    window.removeEventListener?.('fw-panel-state', onPanelState);
    if (panel.isConnected) panel.remove(); if (style.isConnected) style.remove();
    if (window.FrameWorkUI === api) delete window.FrameWorkUI;
  }
  document.addEventListener?.('visibilitychange', onVisibilityChange);
  document.addEventListener?.('pointermove', onPointerMove);
  document.addEventListener?.('pointerup', onPointerUp);
  document.addEventListener?.('pointercancel', onPointerCancel);
  // The native panel reports attach/detach; refresh the settings toggle if it is showing.
  function onPanelState() { if (visible) render(); }
  window.addEventListener?.('fw-panel-state', onPanelState);
  const api = {receive,receiveState,toggleMenu,dispose,close:() => { if (visible) hide(); },
    heartbeat:() => { lease = Date.now(); }};
  window.FrameWorkUI = api;
  call('get_state').then(r => { if (r.ok) receiveState(r.value); });
})();
