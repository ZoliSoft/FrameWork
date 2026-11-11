/* FrameWork panel in Steam's main overlay. All nodes are owned by this module. */
(() => {
  'use strict';
  if (window.FrameWorkUI?.dispose) window.FrameWorkUI.dispose();
  const PANEL = '@panel';
  const css = `
  #framework-main{--fw-accent:var(--fw-theme-accent,#a675ff);--fw-accent-soft:var(--fw-theme-accent-soft,#7050b8);
    --fw-tile-min:87px;--fw-tile-height:86px;--fw-grid-gap:10px;--fw-icon-shell:48px;
    --fw-tile-icon:35px;--fw-rail-icon:32px;--fw-action-icon:39px;
    --fw-secondary-icon:31px;--fw-choice-icon:34px;--fw-choice-image:24px;
    --fw-accent-blue:var(--fw-theme-blue,#30b9ff);--fw-inactive:var(--fw-theme-inactive,#8795a5);
    --fw-scroll-track:var(--fw-surface);--fw-scroll-thumb:var(--fw-theme-scroll-thumb,#6555b5);
    --fw-surface:var(--fw-theme-surface,#111e2c);--fw-surface-raised:var(--fw-theme-surface-raised,#1a2e42);
    --fw-text:var(--fw-theme-text,#f4f8ff);--fw-border:var(--fw-theme-border,#547b9a);
    --fw-control:var(--fw-theme-control,#29445e);--fw-control-hover:var(--fw-theme-control-hover,#40739a);
    --fw-focus:var(--fw-theme-focus,#9ad5ff);--fw-selected:var(--fw-theme-selected,#353365);
    --fw-danger:var(--fw-theme-danger,#562e3c);
    position:fixed;z-index:99999;top:11px;right:11px;width:min(500px,92vw);
    max-height:86vh;overflow:visible;border-radius:15px;background:transparent;color:var(--fw-text);
    border:0;font:17px system-ui,sans-serif;gap:8px;
    padding:0;box-sizing:border-box;display:none;flex-direction:column;text-align:left;
    transform:scale(.9);transform-origin:top right;scrollbar-color:var(--fw-scroll-thumb) var(--fw-scroll-track)}
  #framework-main *{box-sizing:border-box}
  #framework-main .fw-body,#framework-main .fw-strip{background:var(--fw-surface);border:1px solid var(--fw-border);
    border-radius:15px;box-shadow:0 12px 45px #000b;overflow:hidden}
  #framework-main .fw-body{flex:1;min-height:0;display:flex;flex-direction:row}
  /* Control Strip: the most-used controls in a separate card above the panel. */
  #framework-main .fw-strip{flex:0 0 auto;display:flex;align-items:center;gap:5px;padding:7px 8px;flex-wrap:wrap}
  #framework-main .fw-strip-spacer{flex:1}
  #framework-main button.fw-chip,#framework-main .fw-chip{display:inline-flex;align-items:center;gap:5px;min-height:40px;
    padding:4px 9px;border-radius:20px;font-size:14px;font-weight:600;white-space:nowrap}
  #framework-main span.fw-chip{border:1px solid transparent;color:var(--fw-text)}
  #framework-main .fw-chip .fw-symbol{width:var(--fw-chip-icon,20px);height:var(--fw-chip-icon,20px);flex:0 0 var(--fw-chip-icon,20px)}
  #framework-main button.fw-chip[aria-pressed=true]{background:var(--fw-accent-soft);border-color:var(--fw-accent)}
  #framework-main button.fw-chip:disabled{opacity:.5}
  #framework-main button.fw-chip.fw-alert-chip{background:var(--fw-danger);border-color:#ff8f8a}
  #framework-main .fw-chip .fw-health-dot{width:11px;height:11px;flex:0 0 11px;border-radius:6px;background:var(--fw-inactive)}
  #framework-main .fw-chip.fw-health-good .fw-health-dot{background:#4fd18b}
  #framework-main .fw-chip.fw-health-degraded .fw-health-dot{background:#ffb35c}
  #framework-main button.fw-strip-btn{position:relative;width:44px;min-width:44px;height:44px;min-height:44px;padding:2px;
    border:0;background:transparent;display:grid;place-items:center;border-radius:9px}
  #framework-main button.fw-strip-btn .fw-symbol{width:var(--fw-strip-icon,38px);height:var(--fw-strip-icon,38px)}
  #framework-main button.fw-strip-btn:hover{background:var(--fw-control-hover)}
  #framework-main button.fw-strip-btn.fw-on{background:var(--fw-selected)}
  #framework-main button.fw-strip-btn.fw-on::after{content:'';position:absolute;left:10px;right:10px;bottom:1px;
    height:3px;border-radius:3px;background:var(--fw-accent);box-shadow:0 0 8px var(--fw-accent)}
  /* PC streaming: a line under the icon on one link, a glow around it on Multi-Link. */
  #framework-main button.fw-strip-btn.fw-stream-single::after{content:'';position:absolute;left:10px;right:10px;bottom:1px;
    height:3px;border-radius:3px;background:var(--fw-accent-blue)}
  #framework-main button.fw-strip-btn.fw-stream-multi{background:var(--fw-selected);
    box-shadow:0 0 0 2px var(--fw-accent),0 0 12px 2px var(--fw-accent)}
  #framework-main button.fw-strip-btn.fw-stream-single:disabled,
  #framework-main button.fw-strip-btn.fw-stream-multi:disabled{opacity:1}
  /* A closed module leaves only the Control Bar and the navigation rail. */
  #framework-main .fw-body.fw-module-closed{align-self:flex-end;background:transparent}
  #framework-main .fw-body.fw-module-closed .fw-rail{border-left:0}
  #framework-main .fw-home-divider + .fw-section.fw-section-break{border-top:0;padding-top:0;margin-top:0}
  #framework-main button.fw-strip-btn.fw-armed{background:var(--fw-danger);outline:2px solid #ff8f8a}
  #framework-main button.fw-strip-btn:disabled{opacity:.4}
  #framework-main .fw-strip-gap{width:6px;flex:0 0 6px}
  #framework-main .fw-strip.fw-collapsed{padding:4px 8px}
  #framework-main .fw-strip.fw-collapsed button.fw-strip-btn{width:34px;min-width:34px;height:34px;min-height:34px}
  #framework-main .fw-strip.fw-collapsed button.fw-strip-btn .fw-symbol{width:30px;height:30px}
  #framework-main .fw-strip.fw-collapsed .fw-chip{min-height:30px;font-size:14px}
  #framework-main button.fw-strip-toggle{width:34px;min-width:34px;height:40px;min-height:40px;padding:0;border-radius:20px;
    display:grid;place-items:center;background:transparent;border-color:transparent}
  #framework-main .fw-strip.fw-collapsed button.fw-strip-toggle{height:30px;min-height:30px}
  #framework-main button.fw-strip-toggle .fw-symbol{width:24px;height:24px}
  #framework-main .fw-content{flex:1;min-width:0;min-height:0;overflow:auto;padding:16px 18px 44px}
  #framework-main .fw-rail{width:56px;flex:0 0 56px;align-self:stretch;display:flex;flex-direction:column;
    align-items:center;gap:8px;padding:14px 5px 10px;border-left:1px solid var(--fw-border);background:var(--fw-surface-raised)}
  #framework-main .fw-rail-bottom{margin-top:auto}
  #framework-main button.fw-rail-tab{position:relative;width:44px;min-width:44px;height:48px;min-height:48px;
    padding:3px;border:0;background:transparent;display:grid;place-items:center}
  #framework-main button.fw-rail-tab:hover{background:var(--fw-control-hover)}
  #framework-main button.fw-rail-tab.fw-active{background:var(--fw-selected)}
  #framework-main button.fw-rail-tab.fw-active::after{content:'';position:absolute;left:10px;right:10px;bottom:2px;
    height:3px;border-radius:3px;background:var(--fw-accent);box-shadow:0 0 8px var(--fw-accent)}
  #framework-main button.fw-rail-tab .fw-symbol{width:var(--fw-rail-icon);height:var(--fw-rail-icon)}
  #framework-main *{scrollbar-color:var(--fw-scroll-thumb) var(--fw-scroll-track)}
  #framework-main::-webkit-scrollbar,#framework-main *::-webkit-scrollbar{width:10px;height:10px}
  #framework-main::-webkit-scrollbar-button,#framework-main *::-webkit-scrollbar-button{display:none;width:0;height:0}
  #framework-main::-webkit-scrollbar-track,#framework-main *::-webkit-scrollbar-track{background:var(--fw-scroll-track);border-radius:10px}
  #framework-main::-webkit-scrollbar-thumb,#framework-main *::-webkit-scrollbar-thumb{background:linear-gradient(var(--fw-accent-blue),var(--fw-scroll-thumb));border:2px solid var(--fw-scroll-track);border-radius:10px}
  #framework-main .fw-head{display:flex;align-items:center;gap:7px;margin-bottom:7px;font-weight:700;font-size:22px}
  #framework-main .fw-head-time{font-size:13px;font-weight:400;color:var(--fw-inactive);white-space:nowrap}
  #framework-main .fw-head.fw-diagnostics-head .fw-head-title{flex:0 0 auto}
  #framework-main .fw-head-time{margin-right:auto}
  #framework-main .fw-home-divider{height:1px;background:var(--fw-border);margin:0 0 10px}
  #framework-main .fw-grid.fw-home-grid{margin:0 0 12px}
  #framework-main .fw-home-grid + .fw-home-divider{margin:0 0 10px}
  #framework-main .fw-head-title{flex:1;min-width:0}
  #framework-main .fw-row{display:flex;gap:8px;align-items:center;margin:8px 0;flex-wrap:wrap}
  #framework-main button{background:var(--fw-control);color:var(--fw-text);border:1px solid var(--fw-border);
    padding:9px 13px;min-height:42px;border-radius:8px;font:inherit;cursor:pointer}
  #framework-main button:hover,#framework-main button:focus-visible{background:var(--fw-control-hover);outline:2px solid var(--fw-focus)}
  #framework-main button.fw-primary{background:var(--fw-selected);border-color:var(--fw-accent)}
  #framework-main button.fw-danger{background:var(--fw-danger);border-color:var(--fw-theme-danger-edge,#915166)}
  #framework-main button.fw-symbol-button{width:44px;min-width:44px;height:44px;min-height:44px;padding:2px;
    border:0;background:transparent;display:grid;place-items:center}
  #framework-main button.fw-symbol-button:hover{background:var(--fw-control-hover);border-radius:9px}
  #framework-main .fw-tab{position:relative}
  #framework-main .fw-tab.fw-active::after{content:'';position:absolute;left:10px;right:10px;bottom:-4px;
    height:4px;border:2px solid var(--fw-accent);border-top:0;border-radius:0 0 4px 4px;box-shadow:0 2px 7px var(--fw-accent)}
  #framework-main .fw-state .fw-symbol path:last-child,#framework-main .fw-state .fw-symbol circle{stroke:var(--fw-inactive)}
  #framework-main .fw-state.fw-on .fw-symbol path:last-child,#framework-main .fw-state.fw-on .fw-symbol circle{stroke:var(--fw-accent);filter:drop-shadow(0 0 4px var(--fw-accent))}
  #framework-main .fw-symbol{width:var(--fw-action-icon);height:var(--fw-action-icon);display:block}
  #framework-main .fw-symbol stop:first-child,#framework-main .fw-logo stop:first-child{stop-color:var(--fw-accent-blue)}
  #framework-main .fw-symbol stop:last-child,#framework-main .fw-logo stop:last-child{stop-color:var(--fw-accent)}
  #framework-main .fw-rail-tab.fw-attention{box-shadow:0 0 0 2px var(--fw-theme-danger-edge,#915166);border-radius:9px}
  #framework-main .fw-device{display:flex;align-items:center;gap:10px;background:var(--fw-surface-raised);
    padding:8px 10px;border-radius:9px;margin:6px 0;min-width:0}
  #framework-main .fw-device .fw-symbol{width:var(--fw-secondary-icon);height:var(--fw-secondary-icon);flex:0 0 var(--fw-secondary-icon)}
  #framework-main .fw-device-text{flex:1;min-width:0;display:flex;flex-direction:column;gap:2px}
  #framework-main .fw-device-name{overflow-wrap:anywhere}
  #framework-main .fw-device-actions{display:flex;gap:6px;flex-wrap:wrap;justify-content:flex-end}
  #framework-main .fw-device-actions button{min-height:36px;padding:6px 10px;font-size:15px}
  #framework-main .fw-battery{color:var(--fw-accent)}
  #framework-main .fw-battery.fw-low{color:var(--fw-accent-blue)}
  #framework-main .fw-battery-meter{display:inline-flex;align-items:center;gap:2px;width:58px;height:16px;
    flex:0 0 58px;--fw-battery-fill-color:var(--fw-accent)}
  #framework-main .fw-battery-meter.fw-low{--fw-battery-fill-color:var(--fw-accent-blue)}
  #framework-main .fw-battery-segment{position:relative;display:block;flex:0 0 13px;height:14px;
    background:var(--fw-control);clip-path:polygon(28% 0,100% 0,72% 100%,0 100%)}
  #framework-main .fw-battery-segment::before{content:'';position:absolute;left:0;top:0;bottom:0;
    width:var(--fw-battery-fill,0%);background:var(--fw-battery-fill-color)}
  #framework-main .fw-battery-percent{min-width:38px;text-align:right;font-variant-numeric:tabular-nums}
  #framework-main .fw-stepper-label{flex-basis:100%}
  #framework-main .fw-stepper-value{min-width:72px;text-align:center;font-variant-numeric:tabular-nums}
  #framework-main .fw-charging{color:#8ee6a8}
  #framework-main .fw-haptic .fw-symbol{filter:hue-rotate(-40deg) saturate(1.3)}
  #framework-main .fw-device-header{display:flex;align-items:center;gap:12px;margin-bottom:4px}
  #framework-main .fw-device-header .fw-spacer,#framework-main .fw-row .fw-spacer{flex:1}
  #framework-main .fw-splash-preview{display:block;max-width:200px;max-height:200px;object-fit:contain;
    background:var(--fw-surface-raised);border:1px solid var(--fw-border);border-radius:8px;margin:8px auto}
  #framework-main .fw-switch-label{display:flex;align-items:center;gap:12px;font-weight:650;cursor:pointer}
  #framework-main input[type=checkbox]{appearance:none;-webkit-appearance:none;position:relative;margin:0;flex:0 0 52px;
    min-height:0;padding:0;border:0;
    width:52px;height:30px;border-radius:15px;background:var(--fw-inactive);cursor:pointer;transition:background .15s}
  #framework-main input[type=checkbox]::before{content:'';position:absolute;top:3px;left:3px;width:24px;height:24px;
    border-radius:12px;background:#fff;transition:transform .15s}
  #framework-main input[type=checkbox]:checked{background:var(--fw-accent)}
  #framework-main input[type=checkbox]:checked::before{transform:translateX(22px)}
  #framework-main input[type=checkbox]:disabled{opacity:.55}
  #framework-main button.fw-symbol-button.fw-searching{background:var(--fw-accent-soft);border-radius:9px;
    animation:fw-search-pulse 1.4s ease-in-out infinite}
  @keyframes fw-search-pulse{50%{opacity:.6}}
  #framework-main .fw-diagnostic-section{margin:14px 0 4px;padding-top:10px;border-top:1px solid #ffffff1f;
    font-size:13px;font-weight:700;letter-spacing:.06em;text-transform:uppercase;color:var(--fw-inactive)}
  #framework-main .fw-health-state{display:flex;align-items:center;gap:9px;font-weight:650;margin-bottom:6px}
  #framework-main .fw-health-dot{width:12px;height:12px;border-radius:6px;flex:0 0 12px;background:var(--fw-inactive)}
  #framework-main .fw-health-good .fw-health-dot{background:#4fd18b}
  #framework-main .fw-health-degraded .fw-health-dot{background:#ffb35c}
  #framework-main .fw-event{display:grid;grid-template-columns:auto 1fr;gap:2px 9px;padding:6px 0;
    border-top:1px solid #ffffff14;font-size:15px}
  #framework-main .fw-event-time{color:var(--fw-inactive);font-variant-numeric:tabular-nums}
  #framework-main .fw-event-warn .fw-event-text{color:#ffd29a}
  #framework-main .fw-event-bad .fw-event-text{color:#ffb1af}
  #framework-main .fw-event-near{grid-column:2;color:var(--fw-inactive);font-size:13px}
  #framework-main .fw-code{font-family:monospace;background:var(--fw-surface-raised);padding:8px;border-radius:7px;overflow-wrap:anywhere}
  #framework-main .fw-tile-edit{position:absolute;top:0;left:0;z-index:2;width:31px!important;
    min-width:31px!important;height:31px!important;min-height:31px!important;padding:0!important}
  #framework-main .fw-tile-edit .fw-symbol{width:var(--fw-secondary-icon);height:var(--fw-secondary-icon)}
  #framework-main .fw-icon-results{display:grid;grid-template-columns:repeat(auto-fill,minmax(var(--fw-icon-result-min,78px),1fr));gap:6px;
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
  #framework-main button.fw-folder-gear .fw-symbol{width:var(--fw-secondary-icon);height:var(--fw-secondary-icon)}
  #framework-main button:disabled{opacity:.44;cursor:default}
  #framework-main input,#framework-main select{font:inherit;min-height:42px;border-radius:7px;
    background:var(--fw-control);color:var(--fw-text);border:1px solid var(--fw-border);padding:7px;max-width:100%}
  #framework-main .fw-list{margin:8px 0 15px;display:flex;flex-direction:column;gap:8px}
  #framework-main .fw-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(var(--fw-tile-min),1fr));gap:var(--fw-grid-gap);
    margin:10px 0 18px;min-height:36px;border-radius:10px}
  #framework-main .fw-grid.fw-unlocked{outline:1px dashed var(--fw-border);padding:5px}
  #framework-main .fw-tile{position:relative;min-width:0;padding:6px;border:1px solid var(--fw-border);
    border-radius:10px;background:var(--fw-surface-raised)}
  #framework-main .fw-unlocked .fw-tile{touch-action:none}
  #framework-main .fw-tile,#framework-main .fw-tile *{user-select:none;-webkit-user-select:none;-webkit-user-drag:none}
  #framework-main .fw-drop-into{outline:2px solid var(--fw-accent)!important;outline-offset:2px;
    background:var(--fw-selected)!important;box-shadow:0 0 12px var(--fw-accent)}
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
  #framework-main button.fw-picker-option[aria-selected="true"]{background:var(--fw-selected);border-color:var(--fw-accent)}
  #framework-main .fw-picker-option span:last-child{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
  #framework-main .fw-picker-app-row{display:flex;align-items:stretch;gap:5px;min-height:52px}
  #framework-main .fw-picker-app-row .fw-picker-option{flex:1;min-width:0}
  #framework-main button.fw-ignore-app{flex:none;width:52px;min-width:52px;min-height:52px;padding:4px;border-radius:7px;
    color:var(--fw-inactive);background:transparent}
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
  #framework-main button.fw-choice[aria-checked="true"]{background:var(--fw-selected);border-color:var(--fw-accent);
    box-shadow:0 0 0 2px var(--fw-accent-soft)}
  #framework-main button.fw-choice .fw-app-icon-shell{width:var(--fw-choice-icon);height:var(--fw-choice-icon);padding:2px}
  #framework-main button.fw-choice .fw-tile-icon{width:var(--fw-choice-image);height:var(--fw-choice-image)}
  #framework-main button.fw-choice .fw-tile-fallback{font-size:13px}
  #framework-main .fw-tile.fw-selected{border-color:var(--fw-accent);box-shadow:0 0 0 2px var(--fw-accent-soft)}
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
  #framework-main .fw-tile-button{width:100%;min-height:var(--fw-tile-height);display:flex;flex-direction:column;align-items:center;
    justify-content:center;gap:5px;padding:5px;border:0;background:transparent;overflow-wrap:anywhere;font-size:12px}
  #framework-main .fw-tile-button:hover{background:var(--fw-control-hover)}
  #framework-main .fw-app-icon-shell{width:var(--fw-icon-shell);height:var(--fw-icon-shell);padding:3px;display:grid;place-items:center;
    background:linear-gradient(135deg,var(--fw-accent-blue),var(--fw-accent));clip-path:polygon(27% 0,73% 0,100% 27%,100% 73%,73% 100%,27% 100%,0 73%,0 27%)}
  #framework-main .fw-app-icon-face{width:100%;height:100%;display:grid;place-items:center;
    background:var(--fw-surface);clip-path:polygon(27% 0,73% 0,100% 27%,100% 73%,73% 100%,27% 100%,0 73%,0 27%)}
  #framework-main .fw-tile-icon{width:var(--fw-tile-icon);height:var(--fw-tile-icon);object-fit:contain}
  #framework-main .fw-tile-fallback{font-size:18px;font-weight:750;color:var(--fw-text)}
  #framework-main .fw-tile-name{width:100%;text-align:center;line-height:1.15;overflow-wrap:anywhere}
  #framework-main .fw-tile-close{position:absolute;top:0;right:0;z-index:2;width:31px!important;
    min-width:31px!important;height:31px!important;min-height:31px!important;padding:0!important}
  #framework-main .fw-tile-close .fw-symbol{width:var(--fw-secondary-icon);height:var(--fw-secondary-icon)}
  #framework-main .fw-count{position:absolute;bottom:4px;left:6px;min-width:18px;height:18px;border-radius:9px;background:var(--fw-accent);color:var(--fw-surface);font-size:12px;line-height:18px;text-align:center}
  #framework-main .fw-running{position:absolute;bottom:4px;left:50%;width:14px;height:3px;margin-left:-7px;border-radius:2px;background:var(--fw-accent-blue)}
  #framework-main .fw-item{background:var(--fw-surface-raised);padding:9px;border-radius:9px;display:flex;
    justify-content:space-between;align-items:center;gap:9px;min-width:0}
  #framework-main .fw-item-label{flex:1;min-width:0;overflow-wrap:anywhere}
  #framework-main .fw-foldout{margin:4px 0 14px 12px;padding:5px 0 3px 12px;border-left:2px solid var(--fw-border)}
  #framework-main .fw-muted{color:var(--fw-inactive);font-size:14px}
  #framework-main .fw-section{font-weight:650;margin:16px 0 7px;font-size:18px}
  #framework-main .fw-section.fw-section-break{border-top:1px solid var(--fw-border);padding-top:14px;margin-top:17px}
  #framework-main .fw-section-row{display:flex;align-items:center;gap:8px;margin:16px 0 7px}
  #framework-main .fw-section-row .fw-section{margin:0;flex:1;min-width:0}
  #framework-main .fw-section-row .fw-system-wide{margin:0;white-space:nowrap;font-size:14px}
  #framework-main button.fw-icon-size{width:52px;height:52px;min-height:52px;padding:0;border:0;background:transparent;
    display:grid;place-items:center;clip-path:polygon(27% 0,73% 0,100% 27%,100% 73%,73% 100%,27% 100%,0 73%,0 27%)}
  #framework-main button.fw-icon-size:hover,#framework-main button.fw-icon-size:focus-visible{background:var(--fw-control-hover)}
  #framework-main button.fw-icon-size[aria-pressed=true]{background:var(--fw-selected)}
  #framework-main .fw-size-example{display:grid;place-items:center;font-weight:800;color:var(--fw-text);line-height:1;
    background:linear-gradient(135deg,var(--fw-accent-blue),var(--fw-accent));
    clip-path:polygon(27% 0,73% 0,100% 27%,100% 73%,73% 100%,27% 100%,0 73%,0 27%)}
  #framework-main .fw-size-example-label{width:calc(100% - 4px);height:calc(100% - 4px);display:grid;place-items:center;
    background:var(--fw-surface);clip-path:polygon(27% 0,73% 0,100% 27%,100% 73%,73% 100%,27% 100%,0 73%,0 27%)}
  #framework-main .fw-size-example-small{width:25px;height:25px;font-size:13px}
  #framework-main .fw-size-example-medium{width:34px;height:34px;font-size:17px}
  #framework-main .fw-size-example-large{width:43px;height:43px;font-size:21px}
  #framework-main .fw-error{color:#ffb1af;font-size:14px;margin:7px 0}
  #framework-main .fw-form{display:flex;flex-direction:column;gap:10px;margin-top:12px}
  #framework-main .fw-form label{display:flex;flex-direction:column;gap:5px}
  #framework-main .fw-theme-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(135px,1fr));gap:9px}
  #framework-main button.fw-theme-card{display:flex;flex-direction:column;align-items:flex-start;gap:8px;text-align:left}
  #framework-main button.fw-theme-card[aria-pressed="true"]{outline:2px solid var(--fw-focus)}
  #framework-main .fw-theme-swatches{display:flex;gap:5px}
  #framework-main .fw-theme-swatch{width:23px;height:23px;border-radius:50%;border:1px solid var(--fw-border)}
  #framework-main .fw-theme-dialog{width:min(100%,470px);max-height:calc(100% - 20px);overflow:auto}
  #framework-main .fw-movie-dialog{width:min(100%,470px);max-height:calc(100% - 20px);overflow:auto}
  #framework-main .fw-movie-dialog .fw-movie-item{margin:6px 0}
  #framework-main .fw-theme-colors{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:7px;margin:10px 0}
  #framework-main button.fw-theme-color{display:flex;align-items:center;gap:7px;min-width:0;text-align:left;font-size:14px;padding:5px 7px}
  #framework-main .fw-theme-color .fw-theme-swatch{flex:0 0 23px}
  #framework-main .fw-color-picker{padding:9px;border:1px solid var(--fw-border);border-radius:8px;background:var(--fw-surface)}
  #framework-main .fw-color-presets{display:grid;grid-template-columns:repeat(8,1fr);gap:5px;margin:8px 0}
  #framework-main button.fw-color-choice{width:100%;min-width:0;min-height:34px;padding:0;border-radius:6px}
  #framework-main .fw-color-sliders{display:grid;gap:4px}
  #framework-main .fw-color-sliders label{display:grid;grid-template-columns:80px 1fr;align-items:center;font-size:13px}
  #framework-main .fw-color-sliders input[type=range]{width:100%;min-height:32px;padding:0;accent-color:var(--fw-accent)}
  #framework-main .fw-movie-picker{position:relative}
  #framework-main button.fw-movie-toggle{width:100%;text-align:left}
  #framework-main .fw-movie-options{max-height:210px;overflow:auto;border:1px solid var(--fw-border);border-radius:8px;background:var(--fw-surface-raised)}
  #framework-main .fw-movie-options button{display:block;width:100%;text-align:left;border:0;border-radius:0}
  #framework-main .fw-movie-options button[aria-selected="true"]{background:var(--fw-selected)}
  #framework-main .fw-movie-group{padding:7px 10px 3px;font-size:13px;color:var(--fw-inactive);border-top:1px solid var(--fw-border)}
  #framework-main .fw-movie-current{margin:0 0 7px}
  #framework-main .fw-system-wide{margin-top:12px}
  #framework-main .fw-dialog-head{display:flex;align-items:center;gap:8px;margin:-6px -6px 4px 0}
  #framework-main .fw-dialog-head strong{flex:1;min-width:0}
  #framework-main .fw-dialog-head .fw-symbol-button,#framework-main .fw-field-row .fw-symbol-button{flex:none}
  #framework-main .fw-field-row{display:flex;align-items:center;gap:8px}
  #framework-main .fw-field-row input{flex:1;min-width:0}
  #framework-main button.fw-theme-new{justify-content:center;border-style:dashed}
  #framework-main .fw-picker-head{display:flex;align-items:center;gap:8px}
  #framework-main .fw-picker-head strong{flex:1}
  #framework-main .fw-locked{opacity:.55}
  #framework-main .fw-locked :disabled{opacity:1}
  #framework-main .fw-stream-note{margin:4px 0 8px}
  #framework-main button.fw-color-choice[aria-pressed="true"]{outline:3px solid var(--fw-focus);outline-offset:1px}
  #framework-main .fw-color-picker .fw-theme-swatch{display:inline-block;vertical-align:middle;margin-left:8px}
  #framework-main .fw-video-dialog{width:min(100%,470px);max-height:calc(100% - 20px);overflow:auto}
  #framework-main .fw-video-dialog video{display:block;width:100%;max-height:300px;background:#000;border-radius:8px;margin:10px 0}
  #framework-main .fw-movie-list{display:flex;flex-direction:column;gap:5px}
  #framework-main .fw-movie-item{padding:8px 10px;border:1px solid var(--fw-border);border-radius:8px;background:var(--fw-surface-raised)}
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
    padding:5px 0;border-top:1px solid var(--fw-border)}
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
  let sequence = 0, glyphSequence = 0, snapshot = null, visible = false, moduleClosed = false, page = 'home';
  let expandedFolder = '', addDestination = PANEL, addChoice = '', addName = '';
  let addMode = 'app', newFolderName = '', folderEditId = '', folderEditName = '', locationOpen = false;
  let layoutUnlocked = false, selected = null, edit = null, editName = '', appPickerOpen = false;
  let exitConfirm = false, removeFolderId = '', ignoredOpen = false;
  // Custom icon chooser shared by Add and Edit; addIcon is the Add page's pending choice.
  let iconPicker = {open:false, source:'system', query:'', results:null, loading:false}, addIcon = null;
  let coolingStatus = null, coolingLoading = false, coolingLiveElement = null, coolingDetailElement = null;
  let diagnosticsStatus = null, diagnosticsLoading = false, diagnosticsElement = null, diagnosticsTimeElement = null, healthExpanded = false;
  let tweaksStatus = null, tweaksLoading = false, repairConfirm = false, stopGameConfirm = '';
  let devicesStatus = null, devicesLoading = false, forgetConfirm = null, deviceWorking = null;
  let customizationStatus = null, customizationLoading = false, themePreview = '', themeDraft = null;
  let themeModalOpen = false, themeModalScroll = 0, themeColorKey = '', themeDeleteConfirm = '';
  let movieFolderDraft = '', movieModalOpen = false, movieModalScroll = 0, movieImportChoice = '';
  let splashModalOpen = false, splashStatus = null, splashFolderDraft = '', splashChoice = '', splashBusy = false;
  let movieChoice = 'default', movieDropdownOpen = false, moviePreviewId = '';
  let movieRemoveConfirm = '', previewVideo = null, movieBusy = '';
  // A slider drag must not be cut short by a background state push rebuilding the panel.
  let renderHeld = false, renderPending = false;
  const THEME_DEFAULTS = {accent:'#a675ff','accent-soft':'#7050b8',blue:'#30b9ff',
    surface:'#111e2c','surface-raised':'#1a2e42',control:'#29445e',
    'control-hover':'#40739a',border:'#547b9a',focus:'#9ad5ff',selected:'#353365',
    'scroll-thumb':'#6555b5',text:'#f4f8ff',inactive:'#8795a5'};
  const THEME_LABELS = {accent:'Accent','accent-soft':'Accent fill',blue:'Second accent',
    surface:'Background','surface-raised':'Cards',control:'Buttons',
    'control-hover':'Button hover',border:'Borders',focus:'Focus outline',
    selected:'Selected', 'scroll-thumb':'Scrollbar',text:'Text',inactive:'Muted text'};
  let stripStatus = null, stripLoading = false, stripBusy = '', stripElement = null;
  let stripArmed = '', stripArmTimer = 0;
  let coolingDraft = null, coolingDirty = false, coolingPickerOpen = false;
  let content = null, dragHint = null, pickerListElement = null, renderedPage = '';
  let audioContext = null;
  let press = null, suppressClick = null, dropMarked = null;
  let stopped = false, error = '', lease = Date.now();
  const watchdog = setInterval(() => { if (Date.now() - lease > 18000) dispose(); }, 4000);
  const coolingPoll = setInterval(() => { if (visible && page === 'cooling') refreshCooling(); }, 3000);
  const diagnosticsPoll = setInterval(() => { if (visible && page === 'diagnostics') refreshDiagnostics(); }, 5000);
  const tweaksPoll = setInterval(() => { if (visible && page === 'tweaks') refreshTweaks(); }, 5000);
  const devicesPoll = setInterval(() => { if (visible && page === 'devices') refreshDevices(); }, 2000);
  const stripPoll = setInterval(() => { if (visible) refreshStrip(); }, 5000);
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
  // Small icons drawn without the octagon frame, for Control Strip chips.
  const PLAIN_GLYPHS = new Set(['plug', 'battery', 'chevron_up', 'chevron_down', 'alert']);
  // `shapes` draws SteamVR's own 36x36 icon (filled paths) inside the octagon frame instead of
  // a FrameWork drawing; `fill` is its colour, FrameWork's gradient by default.
  function glyph(kind, shapes = null, fill = '') {
    const id = 'fw-glyph-' + ++glyphSequence;
    const svg = svgNode('svg', {viewBox:'0 0 64 64',class:'fw-symbol','aria-hidden':'true'});
    const gradient = svgNode('linearGradient', {id,x1:'0%',y1:'0%',x2:'100%',y2:'100%'});
    append(gradient, svgNode('stop', {offset:'0%','stop-color':'var(--fw-accent-blue)'}),
      svgNode('stop', {offset:'100%','stop-color':'var(--fw-accent)'}));
    svg.appendChild(append(svgNode('defs'), gradient));
    if (kind !== 'trash' && !PLAIN_GLYPHS.has(kind)) svg.appendChild(svgNode('path',
      {d:'M20 3H44L61 20V44L44 61H20L3 44V20Z',fill:'var(--fw-surface)',
        stroke:`url(#${id})`,'stroke-width':'3'}));
    // Module tab drawings fill the whole square; shrink them to sit inside the octagon.
    const target = ['apps', 'fan', 'heartbeat', 'palette'].includes(kind)
      ? svg.appendChild(svgNode('g', {transform:'translate(7.7 7.7) scale(0.76)'})) : svg;
    const paths = {
      lock:'M24 29V24a8 8 0 0 1 16 0v5 M22 29h20v17H22z M32 36v5',
      unlock:'M24 29V24a8 8 0 0 1 15-4 M22 29h20v17H22z M32 36v5',
      plus:'M32 20v24 M20 32h24',
      refresh:'M45 26a14 14 0 1 0 1 10 M46 15v11H35',
      close:'M23 23l18 18 M41 23L23 41',
      attach:'M20 20v24 M45 32H26 M33 25l-7 7 7 7',
      popout:'M20 26v18h24V26 M26 34h12 M32 30V16 M26 22l6-6 6 6',
      back:'M39 21L27 32l12 11',
      trash:'M20 20h24 M25 20l2 31h10l2-31 M28 16h8 M30 26v18 M34 26v18',
      apps:'M17 17h12v12H17z M35 17h12v12H35z M17 35h12v12H17z M35 35h12v12H35z',
      pencil:'M18 46l3-11 19-19 8 8-19 19z M37 19l8 8 M21 35l8 8',
      wrench:'M44 15a10 10 0 0 0-12 13L16 44l4 4 16-16a10 10 0 0 0 13-12l-6 6-6-1-1-6z',
      bluetooth:'M22 23l20 18-10 9V14l10 9-20 18',
      keyboard:'M14 22h36v20H14z M20 28h2 M27 28h2 M34 28h2 M41 28h2 M22 36h20',
      mouse:'M22 26a10 10 0 0 1 20 0v12a10 10 0 0 1-20 0z M32 16v10',
      gamepad:'M18 26h28l5 15a4 4 0 0 1-7 3l-5-6H25l-5 6a4 4 0 0 1-7-3z M24 30v6 M21 33h6 M40 31h1 M44 34h1',
      headphones:'M18 40v-6a14 14 0 0 1 28 0v6 M16 38h6v10h-6z M42 38h6v10h-6z',
      speaker:'M18 27h7l10-8v26l-10-8h-7z M41 25a10 10 0 0 1 0 14',
      phone:'M24 14h16v36H24z M30 45h4',
      computer:'M15 18h34v22H15z M26 46h12 M32 40v6',
      search:'M39 28a11 11 0 1 1-22 0a11 11 0 1 1 22 0z M36 36l11 11',
      wifi:'M14 29a26 26 0 0 1 36 0 M20 36a17 17 0 0 1 24 0 M26 43a8 8 0 0 1 12 0 M32 49v.5',
      airplane:'M32 13c2 0 3 2 3 5v9l14 8v4l-14-4v8l5 4v3l-8-2-8 2v-3l5-4v-8l-14 4v-4l14-8v-9c0-3 1-5 3-5z',
      room_view:'M15 22v-6h8 M41 16h8v6 M49 42v6h-8 M23 48h-8v-6 M19 32s5-8 13-8 13 8 13 8-5 8-13 8-13-8-13-8z M32 29.5a2.5 2.5 0 1 1 0 5a2.5 2.5 0 1 1 0-5z',
      playspace:'M11 47l9-13h24l9 13z M32 17a4 4 0 1 1 0 8a4 4 0 1 1 0-8z M32 25v13 M26 31h12',
      stream_pc:'M16 19h32v21H16z M26 46h12 M32 40v6 M25 31a10 10 0 0 1 14 0 M29 35a4 4 0 0 1 6 0',
      plug:'M26 12v11 M38 12v11 M21 23h22v8a11 11 0 0 1-22 0z M32 42v10',
      battery:'M10 22h38v20H10z M48 28h5v8h-5',
      chevron_up:'M20 38l12-12 12 12',
      chevron_down:'M20 26l12 12 12-12',
      alert:'M32 12l22 38H10z M32 26v12 M32 44v1',
      vr_headset:'M14 24h36a4 4 0 0 1 4 4v10a4 4 0 0 1-4 4H40l-4-6h-8l-4 6H14a4 4 0 0 1-4-4V28a4 4 0 0 1 4-4z',
      vr_controller:'M21 23a11 11 0 1 1 22 0 M28 26h8v20a4 4 0 0 1-8 0z M31 32h2',
      vr_tracker:'M32 17l16 8v6l-16 8-16-8v-6z M32 39v8 M24 48h16',
      vr_base_station:'M20 15h24v24H20z M26 21h12v12H26z M32 39v8 M24 48h16',
      haptic_vest:'M24 14l-8 6v30h32V20l-8-6-8 6z M32 20v30 M22 28h3 M39 28h3 M22 36h3 M39 36h3 M22 44h3 M39 44h3',
      haptic_arms:'M14 25h36v14H14z M21 30v4 M28 30v4 M36 30v4 M43 30v4',
      haptic_hands:'M24 48V31l-5-8 M24 31V17 M30 30V13 M36 30V15 M42 32V21 M24 48h16l2-16 M28 40h2 M34 40h2',
      haptic_feet:'M26 13h10v22l11 6v7H22V23z M27 42h2 M34 42h2 M41 42h2',
      haptic_face:'M14 26h36v9a7 7 0 0 1-7 7H21a7 7 0 0 1-7-7z M21 34h2 M31 34h2 M41 34h2',
      haptic_glove:'M24 48V31l-5-8 M24 31V17 M30 30V13 M36 30V15 M42 32V21 M24 48h16l2-16 M24 42h18',
    };
    if (kind === 'heartbeat') {
      target.appendChild(svgNode('path', {d:'M7 33h10l6-11 8 22 7-16 4 5h15',fill:'none',
        stroke:`url(#${id})`,'stroke-width':'4.5','stroke-linecap':'round','stroke-linejoin':'round'}));
    } else if (kind === 'palette') {
      target.appendChild(svgNode('path', {d:'M32 9C19 9 9 19 9 32s10 23 23 23h5c5 0 7-4 4-8-2-3 0-6 4-6h5c8 0 12-5 12-12C62 18 48 9 32 9Z',
        fill:'none',stroke:`url(#${id})`,'stroke-width':'3.5','stroke-linejoin':'round'}));
      for (const [cx,cy] of [[20,32],[26,20],[40,18],[50,29],[30,44]])
        target.appendChild(svgNode('circle', {cx,cy,r:3,fill:`url(#${id})`}));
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
        fill:'none',stroke:`url(#${id})`,'stroke-width':'2.5','stroke-linejoin':'round',transform:'translate(0 -3) scale(.84) translate(6 6)'}));
      svg.appendChild(svgNode('circle', {cx:32,cy:32,r:5.5,fill:'none',stroke:`url(#${id})`,'stroke-width':'2.5'}));
    } else if (shapes?.length) {
      const group = target.appendChild(svgNode('g', {transform:'translate(14 14)'}));
      for (const shape of shapes) group.appendChild(svgNode('path', {d:shape.d, fill:fill || `url(#${id})`,
        ...(shape.evenodd ? {'fill-rule':'evenodd','clip-rule':'evenodd'} : {})}));
    } else target.appendChild(svgNode('path', {d:paths[kind],fill:'none',stroke:`url(#${id})`,
      'stroke-width':'4','stroke-linecap':'round','stroke-linejoin':'round'}));
    return svg;
  }
  function iconAction(kind, label, click, extraClass = '', soundKind = 'tap') {
    const btn = action(null, click, 'fw-symbol-button' + (extraClass ? ' ' + extraClass : ''), false, soundKind);
    btn.title = label; btn.setAttribute('aria-label', label); btn.appendChild(glyph(kind));
    return btn;
  }
  // Dialog title with its close button on the same line.
  function dialogHead(title, close, label = 'Close') {
    return append(node('div', null, 'fw-dialog-head'), node('strong', title), iconAction('close', label, close, '', 'close'));
  }
  // A field and its buttons on one line (folder pickers).
  function fieldRow(input, ...buttons) { return append(node('div', null, 'fw-field-row'), input, ...buttons); }
  // Every on/off control is a slider switch.
  function switchInput(checked, label) {
    const input = node('input', null, 'fw-switch'); input.type = 'checkbox'; input.checked = !!checked;
    input.setAttribute('role', 'switch'); input.setAttribute('aria-label', label);
    input.setAttribute('aria-checked', checked ? 'true' : 'false');
    input.addEventListener('change', () => input.setAttribute('aria-checked', input.checked ? 'true' : 'false'));
    return input;
  }
  function field(placeholder, value = '', keyboardId = '') {
    const input = node('input'); input.type = 'text'; input.maxLength = 100;
    input.placeholder = placeholder; input.value = value;
    input.dataset.fwKeyboardField = keyboardId;
    return input;
  }
  function setError(message) { error = String(message || '').slice(0, 300); render(); }
  function call(act, arg = {}, timeoutMs = 7000) {
    if (window.FrameWorkDesktop) timeoutMs = Math.max(timeoutMs, 20000);
    return new Promise(resolve => {
      if (stopped || typeof window.frameworkCall !== 'function') {
        resolve({ok:false,error:'Local service is not connected'}); return;
      }
      const id = ++sequence; callbacks.set(id, resolve);
      try { window.frameworkCall(JSON.stringify({id,action:act,arg})); }
      catch (e) { callbacks.delete(id); resolve({ok:false,error:String(e)}); }
      setTimeout(() => { if (callbacks.has(id)) { callbacks.delete(id); resolve({ok:false,error:'Request timed out'}); } }, timeoutMs);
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
  function devicesEnabled() { return snapshot?.config?.modules?.devices?.enabled !== false; }
  function customizationEnabled() { return snapshot?.config?.modules?.customization?.enabled !== false; }
  function stripEnabled() { return snapshot?.config?.modules?.control_strip?.enabled !== false; }
  function stripCollapsed() { return snapshot?.config?.modules?.control_strip?.collapsed === true; }
  function pcStuck() { return tweaksEnabled() && !!snapshot?.pc_desktop?.stuck; }
  function firstPage() {
    return appsEnabled() ? 'home' : coolingEnabled() ? 'cooling' :
      diagnosticsEnabled() ? 'diagnostics' : devicesEnabled() ? 'devices' :
      customizationEnabled() ? 'customization' : tweaksEnabled() ? 'tweaks' : 'manage';
  }
  function currentTheme() { return snapshot?.config?.modules?.customization?.theme || 'classic'; }
  function applyTheme() {
    const id = customizationEnabled() ? themePreview || currentTheme() : 'classic';
    const colors = themeDraft?.colors || snapshot?.themes?.find(theme => theme.id === id)?.colors || {};
    if (window.FrameWorkDesktop) {
      document.documentElement.style.background = colors.surface || THEME_DEFAULTS.surface;
      document.body.style.background = colors.surface || THEME_DEFAULTS.surface;
    }
    for (const name of ['accent','accent-soft','blue','surface','surface-raised','control',
      'control-hover','border','focus','selected','scroll-thumb','text','inactive']) {
      if (colors[name]) panel.style.setProperty?.('--fw-theme-' + name, colors[name]);
      else panel.style.removeProperty?.('--fw-theme-' + name);
    }
  }
  function applyIconSize() {
    const size = snapshot?.config?.modules?.dock_folders?.icon_size || 'medium';
    const metrics = {
      small: ['70px','72px','7px','38px','28px','27px','32px','65px','32px','18px','26px','28px','20px'],
      medium: ['87px','86px','10px','48px','35px','32px','39px','78px','38px','20px','31px','34px','24px'],
      large: ['104px','102px','12px','58px','44px','38px','44px','95px','42px','22px','35px','40px','29px'],
    }[size] || ['87px','86px','10px','48px','35px','32px','39px','78px','38px','20px','31px','34px','24px'];
    ['--fw-tile-min','--fw-tile-height','--fw-grid-gap','--fw-icon-shell','--fw-tile-icon',
      '--fw-rail-icon','--fw-action-icon','--fw-icon-result-min','--fw-strip-icon','--fw-chip-icon',
      '--fw-secondary-icon','--fw-choice-icon','--fw-choice-image']
      .forEach((name, index) => panel.style.setProperty?.(name, metrics[index]));
  }
  function hexToHsl(hex) {
    const [r,g,b] = [1,3,5].map(i => parseInt(hex.slice(i,i+2),16)/255);
    const max = Math.max(r,g,b), min = Math.min(r,g,b), delta = max-min;
    let hue = 0, sat = 0, light = (max+min)/2;
    if (delta) {
      sat = delta/(1-Math.abs(2*light-1));
      switch (max) {
        case r: hue = ((g-b)/delta)%6; break;
        case g: hue = (b-r)/delta+2; break;
        default: hue = (r-g)/delta+4;
      }
      hue = (hue*60+360)%360;
    }
    return [Math.round(hue),Math.round(sat*100),Math.round(light*100)];
  }
  function hslToHex(h,s,l) {
    s/=100; l/=100;
    const chroma=(1-Math.abs(2*l-1))*s, x=chroma*(1-Math.abs((h/60)%2-1)), m=l-chroma/2;
    const [r,g,b] = h<60?[chroma,x,0]:h<120?[x,chroma,0]:h<180?[0,chroma,x]:
      h<240?[0,x,chroma]:h<300?[x,0,chroma]:[chroma,0,x];
    return '#'+[r,g,b].map(v=>Math.round((v+m)*255).toString(16).padStart(2,'0')).join('');
  }
  async function refreshCustomization() {
    if (customizationLoading || !visible || page !== 'customization' || !customizationEnabled()) return;
    customizationLoading = true;
    const reply = await call('customization_status');
    customizationLoading = false;
    if (!visible || page !== 'customization') return;
    customizationStatus = reply.ok ? reply.value : {error:reply.error || 'Customization unavailable'};
    if (reply.ok) {
      const selection = customizationStatus.selection || {};
      movieChoice = customizationStatus.movies?.find(m => selection.id !== '0' ? m.item_id === selection.id :
        m.source !== 'Owned' && m.steam_url === selection.path)?.id || 'default';
    }
    render();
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
    updateDiagnosticsTime();
    if (diagnosticsElement) diagnosticsElement.replaceChildren(...diagnosticCards(diagnosticsStatus));
    else render();
  }
  function updateDiagnosticsTime() {
    if (diagnosticsTimeElement) diagnosticsTimeElement.textContent = diagnosticsStatus?.sampled_at ?
      `Updated: ${new Date(diagnosticsStatus.sampled_at * 1000).toLocaleTimeString()}` : '';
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
  async function refreshStrip(fresh = false) {
    if (stripLoading || !visible || !stripEnabled()) return;
    stripLoading = true;
    const reply = await call('strip_status', {fresh});
    stripLoading = false;
    if (!visible) return;
    if (reply.ok) { stripStatus = reply.value; updateStrip(); }
  }
  // Only the strip changes on its own refresh, so the page below keeps its scroll and edits.
  function updateStrip() {
    if (!stripElement?.isConnected || !visible) { render(); return; }
    const fresh = renderStrip();
    stripElement.className = fresh.className;
    stripElement.replaceChildren(...fresh.children);
    if (bodyElement?.isConnected) reportLayout(bodyElement, looseStripNow);
  }
  // A strip control uses the same validated action as its page, then rereads the strip and,
  // when that page is open, the page too.
  async function stripAction(name, act, arg) {
    stripBusy = name; updateStrip();
    const reply = await call(act, arg);
    if (!reply.ok) setError(reply.error || 'Action failed');
    stripBusy = '';
    if (reply.ok && act === 'strip_action' && reply.value) {
      stripStatus = reply.value;
      updateStrip();
    } else refreshStrip(true);
    if (page === 'devices') refreshDevices();
    if (page === 'tweaks') refreshTweaks();
  }
  function openPage(target) {
    if (!['home','cooling','diagnostics','devices','customization','tweaks'].includes(target)) return;
    leavePage(); page = target; moduleClosed = false; error = ''; render();
    if (target === 'cooling') refreshCooling();
    if (target === 'diagnostics') refreshDiagnostics();
    if (target === 'tweaks') refreshTweaks();
    if (target === 'devices') refreshDevices();
    if (target === 'customization') refreshCustomization();
  }
  function chip(kind, label, click, pressed, busyName, title) {
    const btn = action(null, click, 'fw-chip', stripBusy === busyName || pressed === null);
    if (kind) btn.appendChild(glyph(kind));
    btn.appendChild(node('span', label));
    btn.setAttribute('aria-label', title || label); btn.title = title || label;
    if (pressed !== undefined && pressed !== null) btn.setAttribute('aria-pressed', pressed ? 'true' : 'false');
    return btn;
  }
  // An icon-only octagon button; `confirm` makes the first tap arm it and the second act,
  // for changes that cut the PC stream.
  function stripButton(kind, label, on, act, confirm = '', disabled = false, shapes = null, fill = '') {
    const armed = stripArmed === kind;
    const btn = iconAction(kind, armed ? confirm : label, () => {
      if (confirm && !armed) {
        stripArmed = kind; clearTimeout(stripArmTimer);
        stripArmTimer = setTimeout(() => { if (stripArmed === kind) { stripArmed = ''; updateStrip(); } }, 4000);
        updateStrip(); return;
      }
      stripArmed = ''; act();
    }, 'fw-strip-btn' + (on ? ' fw-on' : '') + (armed ? ' fw-armed' : ''));
    if (shapes?.length) btn.replaceChildren(glyph(kind, shapes, fill));
    btn.disabled = disabled || stripBusy === kind;
    if (on !== undefined) btn.setAttribute('aria-pressed', on ? 'true' : 'false');
    return btn;
  }
  // SteamVR's streaming icon: blue on one link, purple on Multi-Link, grey when not streaming.
  function streamButton(status) {
    const tray = status.tray || {}, links = status.stream_links || 0, present = !!tray.streaming?.present;
    const fill = !present ? 'var(--fw-inactive)' : links >= 2 ? 'var(--fw-accent)' : 'var(--fw-accent-blue)';
    const label = !present ? 'Not streaming from a PC' :
      `${tray.streaming.label || 'PC streaming'}${links >= 2 ? ' · Multi-Link' : links === 1 ? ' · single link' : ''}`;
    const btn = stripButton('stream_pc', label, undefined, () => stripAction('stream_pc', 'strip_action', {name:'streaming'}),
      '', !present, tray.streaming?.icon, fill);
    btn.className += links >= 2 ? ' fw-stream-multi' : links === 1 ? ' fw-stream-single' : '';
    return btn;
  }
  function renderStrip() {
    const status = stripStatus || {};
    const strip = node('div', null, 'fw-strip');
    strip.dataset.fwComponent = 'framework.control_strip';
    strip.setAttribute('role', 'toolbar'); strip.setAttribute('aria-label', 'Control Bar');
    const battery = status.battery;
    const batteryChip = battery?.percent != null ? (() => {
      const power = node('span', null, 'fw-chip');
      power.title = `Frame battery ${battery.percent}% · ${battery.state}`; power.setAttribute('aria-label', power.title);
      const low = battery.percent <= 20 && !battery.charging;
      const meter = node('span', null, 'fw-battery-meter' + (low ? ' fw-low' : ''));
      meter.setAttribute('aria-hidden', 'true');
      for (let index = 0; index < 4; index++) {
        const slice = node('span', null, 'fw-battery-segment');
        slice.style.setProperty('--fw-battery-fill', `${Math.max(0, Math.min(100, (battery.percent - index * 25) * 4))}%`);
        meter.appendChild(slice);
      }
      append(power, meter, node('span', `${battery.percent}%`, 'fw-battery fw-battery-percent' + (low ? ' fw-low' : '')));
      return power;
    })() : null;
    const native = window.frameworkPanel;
    const canDock = !!native || !!snapshot?.panel_attachment;
    const dockAvailable = !!native || !!snapshot?.panel_attachment?.available;
    const attached = native ? !!native.attached : !!snapshot?.panel_attachment?.attached;
    if (canDock) strip.appendChild(stripButton('attach', !dockAvailable ?
      'Dock is unavailable while the dashboard fallback is in use' : attached ?
      'Detach from the active window' : 'Dock beside the active window', attached, async () => {
        if (native) native.attach(!attached);
        else await request('set_panel_attachment', {attached:!attached});
      }, '', !dockAvailable));
    {
      const radios = status.radios || {}, tray = status.tray || {}, bt = status.bluetooth;
      const airplane = radios.airplane === true;
      if ('wifi' in radios) strip.appendChild(stripButton('wifi', radios.wifi ? 'Wi-Fi on' : 'Wi-Fi off', radios.wifi,
        () => stripAction('wifi', 'strip_action', {name:'wifi', enabled:!radios.wifi}),
        radios.wifi ? 'Tap again to turn off Wi-Fi. PC streaming over Wi-Fi stops.' : ''));
      if (bt?.available) strip.appendChild(stripButton('bluetooth',
        `Bluetooth ${bt.enabled ? 'on' : 'off'}${bt.connected ? `, ${bt.connected} connected` : ''}`, bt.enabled,
        () => stripAction('bluetooth', 'set_bluetooth', {enabled:!bt.enabled})));
      if ('airplane' in radios) strip.appendChild(stripButton('airplane', airplane ? 'Airplane mode on' : 'Airplane mode off',
        airplane, () => stripAction('airplane', 'strip_action', {name:'airplane', enabled:!airplane}),
        airplane ? '' : 'Tap again to turn on airplane mode. Wi-Fi, Bluetooth and PC streaming stop.'));
      if (tray.room_view?.present) strip.appendChild(stripButton('room_view',
        tray.room_view.active ? 'Room View on' : 'Room View off', tray.room_view.active,
        () => stripAction('room_view', 'strip_action', {name:'room_view'}), '', false, tray.room_view.icon));
      if (tray.playspace?.present) strip.appendChild(stripButton('playspace', 'Playspace menu', undefined,
        () => stripAction('playspace', 'strip_action', {name:'playspace'}), '', false, tray.playspace.icon));
    }
    strip.appendChild(streamButton(status));
    if (status.pc_stuck) {
      const fix = chip('alert', 'Fix PC Desktop', () => { repairConfirm = false; openPage('tweaks'); });
      fix.className += ' fw-alert-chip'; strip.appendChild(fix);
    }
    strip.appendChild(node('span', null, 'fw-strip-spacer'));
    if (native?.strip) {
      const loose = !!native.stripDetached;
      strip.appendChild(stripButton('popout', loose ? 'Return the Control Bar to the panel' :
        'Detach the Control Bar and move it on its own', loose, () => native.strip(!loose)));
    }
    if (batteryChip) strip.appendChild(batteryChip);
    return strip;
  }
  async function refreshDevices() {
    if (devicesLoading || !visible || page !== 'devices' || !devicesEnabled()) return;
    devicesLoading = true;
    const reply = await call('devices_status');
    devicesLoading = false;
    if (!visible || page !== 'devices') return;
    devicesStatus = reply.ok ? reply.value : {error:reply.error || 'Bluetooth unavailable'};
    render();
  }
  async function deviceRequest(act, arg, working = null) {
    deviceWorking = working; render();
    const reply = await call(act, arg);
    deviceWorking = null;
    if (!reply.ok) { setError(reply.error || 'Bluetooth action failed'); return; }
    error = ''; devicesStatus = reply.value; render();
  }
  function stopDeviceScan() {
    if (devicesStatus?.scanning) { devicesStatus = {...devicesStatus, scanning:false}; call('devices_scan', {enabled:false}); }
  }
  function leavePage() { if (page === 'devices') stopDeviceScan(); themePreview = ''; themeDraft = null;
    themeModalOpen = false; themeColorKey = ''; themeDeleteConfirm = ''; movieDropdownOpen = false; movieModalOpen = false; splashModalOpen = false;
    moviePreviewId = ''; movieRemoveConfirm = ''; forgetConfirm = null; stopGameConfirm = ''; }
  async function tweakAction(act, arg) {
    const reply = await call(act, arg);
    if (!reply.ok) { setError(reply.error || 'Action failed'); return; }
    error = ''; tweaksStatus = reply.value; render();
  }
  function folders() { return dock().folders || []; }
  // The folder that holds Transfer, Logs, Boot_Videos and Splash_Images on the Frame.
  function contentRoot() {
    const conf = snapshot?.config?.modules?.customization || {};
    const from = (path, tail) => typeof path === 'string' && path.endsWith('/' + tail) ? path.slice(0, -tail.length - 1) : '';
    return from(conf.logs_folder, 'Logs') || from(conf.movie_folder, 'Boot_Videos') ||
      from(conf.splash_folder, 'Splash_Images') || from(conf.transfer_folder, 'Transfer') || '~/Documents/FrameWork';
  }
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
    if (page === 'devices' && !devicesEnabled()) page = firstPage();
    if (page === 'customization' && !customizationEnabled()) page = firstPage();
    if (addDestination !== PANEL && !folders().some(f => f.id === addDestination)) addDestination = PANEL;
    if (expandedFolder && !folders().some(f => f.id === expandedFolder)) expandedFolder = '';
    if (folderEditId && !folders().some(f => f.id === folderEditId)) {
      folderEditId = ''; folderEditName = '';
    }
    if (removeFolderId && !folders().some(f => f.id === removeFolderId)) removeFolderId = '';
    if (visible) {
      render();
      if (page === 'cooling' && !coolingStatus) refreshCooling();
      if (page === 'diagnostics' && !diagnosticsStatus) refreshDiagnostics();
      if (page === 'tweaks' && !tweaksStatus) refreshTweaks();
      if (page === 'devices' && !devicesStatus) refreshDevices();
      if (page === 'customization' && !customizationStatus) refreshCustomization();
    }
  }
  function toggleMenu() {
    if (visible) { hide(); return false; }
    visible = true; moduleClosed = false; page = snapshot ? firstPage() : 'home'; error = ''; render();
    if (page === 'cooling') refreshCooling();
    if (page === 'diagnostics') refreshDiagnostics();
    if (page === 'tweaks') refreshTweaks();
    if (page === 'devices') refreshDevices();
    if (page === 'customization') refreshCustomization();
    refreshStrip(true);
    call('get_state').then(r => { if (r.ok) receiveState(r.value);
      else setError(r.error || 'Could not refresh panel'); });
    call('menu_state', {open:true});
    return true;
  }
  function hide() {
    onPointerCancel();
    visible = false; layoutUnlocked = false; selected = null; edit = null; folderEditId = ''; folderEditName = '';
    removeFolderId = ''; exitConfirm = false; repairConfirm = false;
    themePreview = ''; themeDraft = null; themeDeleteConfirm = '';
    themeModalOpen = false; themeColorKey = ''; movieDropdownOpen = false; moviePreviewId = ''; movieModalOpen = false; splashModalOpen = false;
    movieRemoveConfirm = ''; renderHeld = false; renderPending = false;
    stopDeviceScan(); forgetConfirm = null;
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
    const items = [{id:PANEL,name:'Apps'}, ...folders()];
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
    const query = field(iconPicker.source === 'system' ? 'Search icon names' : 'Search file names',
      iconPicker.query, 'icon-search:' + iconPicker.source);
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
  function holdRender() { renderHeld = true; }
  function releaseRender() {
    if (!renderHeld) return;
    renderHeld = false;
    if (renderPending) { renderPending = false; render(); }
  }
  function onPointerUp(event) {
    releaseRender();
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
    releaseRender();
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
      location === PANEL ? 'No apps yet.' : 'This folder is empty.', 'fw-muted'));
    return grid;
  }
  function renderHome() {
    const apps = renderMembers(PANEL);
    apps.classList.add('fw-home-grid');
    content.appendChild(apps);
    content.appendChild(node('div', null, 'fw-home-divider'));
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
        folderEditId = folder.id; folderEditName = folder.name; page = 'folder_edit'; render();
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
      const name = field('Folder name', newFolderName, 'add-folder'); name.maxLength = 42;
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
    const name = field('Optional display name', addName, 'add-app');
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
    const input = field('Display name', editName, 'edit-member:' + edit.location + ':' + edit.key);
    input.addEventListener('input', () => { editName = input.value; });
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
    const name = field('Folder name', folderEditName, 'edit-folder:' + folder.id); name.maxLength = 42;
    name.addEventListener('input', () => { folderEditName = name.value; });
    append(form, append(node('label', 'Folder name'), name),
      action('Save name', async () => {
        const result = await request('rename_folder', {folder_id:folder.id,name:folderEditName.trim()});
        if (result) { folderEditId = ''; folderEditName = ''; page = 'home'; render(); }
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
    const fan = sys.fan || {};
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
    const conflicts = status.conflicts || {};
    const issues = Array.isArray(conflicts.issues) ? conflicts.issues : [];
    cells.push(card('Compatibility', 'framework.conflicts', issues.length
      ? issues.map(issue => [issue.name || 'Conflict', issue.detail || 'Review the conflicting app'])
      : [['Conflicting apps', 'None detected'], ['Fan control', conflicts.fan_safe ? 'Single owner verified' : 'Ownership unavailable']]));
    cells.push(...connectionCard(status, net, stream, value));
    return cells;
  }
  const SOURCE_LABELS = {stream:'Stream', wifi:'Wi-Fi', pc:'PC'};
  const HEALTH_LABELS = {good:'Streaming well', degraded:'Streaming with issues', idle:'Not streaming from a PC'};
  const wifiBand = mhz => mhz == null ? null : mhz < 3000 ? '2.4 GHz' : mhz < 5925 ? '5 GHz' : '6 GHz';
  // One card for everything between the PC and this Frame: overall health, the stream links,
  // the Frame's Wi-Fi underneath them, FrameWork's own Steam bridges, then the event history.
  function connectionCard(status, net, stream, value) {
    const box = node('section', null, 'fw-diagnostic-card');
    box.dataset.fwComponent = 'framework.connection';
    box.appendChild(node('div', 'Connection', 'fw-diagnostic-title'));
    const row = (label, reading) => box.appendChild(append(node('div', null, 'fw-diagnostic-row'),
      node('span', label), node('span', reading)));
    const section = (title, id) => {
      const head = node('div', title, 'fw-diagnostic-section');
      if (id) head.dataset.fwComponent = id;
      box.appendChild(head);
    };
    const health = status.health || null, summary = health?.summary || {};
    const wifi = net.wifi || {}, bridge = net.framework || {};
    const links = Array.isArray(stream.links) ? stream.links : [];

    if (health) {
      const state = summary.state || 'idle';
      box.appendChild(append(node('div', null, 'fw-health-state fw-health-' + state),
        node('span', null, 'fw-health-dot'), node('span', HEALTH_LABELS[state] || HEALTH_LABELS.idle)));
      if (summary.issues?.length) row('Issues now', summary.issues.join(', '));
    }

    section('PC Streaming', 'framework.connection.stream');
    row('Reading', stream.state === 'live' ? 'Live from SteamVR'
      : stream.state === 'last_seen' && stream.observed_at != null
        ? `Last shown ${Math.max(0, status.sampled_at - stream.observed_at)}s ago` : 'Waiting for Steam streaming status');
    for (const link of links) {
      row(link.name, link.connected ? `Connected · ${link.quality || 'quality unavailable'}` : 'Disconnected');
      if (link.connected) row(`${link.name} loss · ping`,
        `${value(link.packet_loss_percent, '%')} · ${value(link.ping_ms, ' ms')}`);
    }

    section('Frame Wi-Fi');
    row('Wi-Fi', wifi.connected == null ? 'Unavailable' : wifi.connected ? 'Connected' : 'Disconnected');
    if (wifi.connected) {
      const band = wifiBand(wifi.frequency_mhz);
      row('Signal', `${value(wifi.signal_dbm, ' dBm')}${band ? ` · ${band} (${wifi.frequency_mhz} MHz)` : ''}`);
      row('Link rate', wifi.rx_mbps == null || wifi.tx_mbps == null ? 'Unavailable' :
        `RX ${wifi.rx_mbps} / TX ${wifi.tx_mbps} Mbit/s`);
    }
    row('Network route', net.interface ? `${net.interface} → ${net.gateway || 'gateway unavailable'}` : 'Unavailable');

    section('FrameWork');
    row('Steam Dashboard', bridge.dashboard ? 'Connected' : 'Disconnected');
    row('FrameWork taskbar', bridge.taskbar ? 'Connected' : 'Disconnected');

    if (health) {
      section('Recent events', 'framework.connection.health');
      row(`Warnings, last ${summary.recent_minutes || 10} min`, String(summary.recent_warnings || 0));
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
    }
    return [box];
  }
  function renderDiagnostics() {
    diagnosticsElement = node('div', null, 'fw-diagnostic-content');
    diagnosticsElement.replaceChildren(...diagnosticCards(diagnosticsStatus));
    content.appendChild(diagnosticsElement);
  }
  // SteamVR setting controls remain visible with their last saved values when the owner is down.
  function vrHelp(text) {
    return node('p', text, 'fw-muted');
  }
  // locked: shown as configured, but only changeable while a PC stream is running.
  const lockedClass = locked => 'fw-row' + (locked ? ' fw-locked' : '');
  function vrToggle(label, name, values, reason, help, locked = false) {
    const box = switchInput(values?.[name] === true, label);
    box.disabled = !values || locked;
    box.addEventListener('change', () => { box.disabled = true; tweakAction('set_vr_setting', {name, value:box.checked}); });
    content.appendChild(append(node('label', null, lockedClass(locked)), box, node('span', label)));
    if (help) content.appendChild(vrHelp(help));
  }
  function vrChoice(label, name, values, options, reason, help, locked = false) {
    const row = node('div', null, lockedClass(locked)); row.setAttribute('role', 'group'); row.setAttribute('aria-label', label);
    row.appendChild(node('span', label));
    for (const [value, text] of options) {
      const current = values?.[name] === value;
      const btn = action(text, () => tweakAction('set_vr_setting', {name, value}), current ? 'fw-primary' : '', !values || current || locked);
      btn.setAttribute('aria-pressed', current ? 'true' : 'false');
      row.appendChild(btn);
    }
    content.appendChild(row);
    if (help) content.appendChild(vrHelp(help));
  }
  function vrStepper(label, name, values, {min, max, step, format, less, more}, reason, help, locked = false) {
    const value = values?.[name];
    const set = next => tweakAction('set_vr_setting', {name, value:Math.round(Math.min(max, Math.max(min, next)) * 1000) / 1000});
    const down = action('−', () => set(value - step), '', !values || locked || value <= min);
    const up = action('+', () => set(value + step), '', !values || locked || value >= max);
    down.setAttribute('aria-label', `${label}: ${less}`); up.setAttribute('aria-label', `${label}: ${more}`);
    content.appendChild(append(node('div', null, lockedClass(locked)), node('span', label, 'fw-stepper-label'),
      node('span', less, 'fw-muted'), down, node('span', values ? format(value) : '—', 'fw-stepper-value'), up,
      node('span', more, 'fw-muted')));
    if (help) content.appendChild(vrHelp(help));
  }
  function renderPcDesktop(status) {
    content.appendChild(node('div', 'PC Desktop', 'fw-section'));
    if (status.paired === false) {
      append(content, node('p', 'Steam on a Linux PC can leave the PC Desktop black after quickly ' +
        'restarting its desktop capture. The FrameWork PC companion watches for this and can fix it, and ' +
        'enables the PC streaming settings below.'),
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
    const focus = switchInput(!!pc.prevention?.installed, 'Keep SteamVR Status from taking focus');
    focus.addEventListener('change', () => { focus.disabled = true; tweakAction('set_desktop_fix', {enabled:focus.checked}); });
    content.appendChild(append(node('label', null, 'fw-row'), focus, node('span', 'Keep SteamVR Status from taking focus')));
    const hangs = capture.hangs_detected || 0;
    content.appendChild(node('p', hangs ? `Stuck captures in Steam's current log: ${hangs}, last on ` +
      new Date(capture.last_hang * 1000).toLocaleString() : "No stuck captures in Steam's current log.", 'fw-muted'));
  }
  function renderTweaks() {
    const status = tweaksStatus;
    if (!status) { content.appendChild(node('p', 'Checking the PC…', 'fw-muted')); return; }
    renderPcDesktop(status);
    const pcVr = status.status?.vr;
    // Older services do not report streaming; keep their controls editable as before.
    const streaming = status.streaming ? status.streaming.active === true : true;
    const saved = !pcVr?.values && status.pc_vr_saved?.values ? status.pc_vr_saved : null;
    const pc = pcVr?.values || saved?.values || null;
    const pcReason = status.paired === false ? 'needs the FrameWork PC companion' :
      !status.status ? 'the PC companion is unreachable' :
      !pcVr ? 'update the PC companion' : (pcVr.reason || 'SteamVR is not running on the PC');
    const frameSaved = !status.frame_vr?.values && status.frame_vr_saved?.values ? status.frame_vr_saved : null;
    const frame = status.frame_vr?.values || frameSaved?.values || null;
    const frameReason = status.frame_vr?.reason || 'SteamVR is not running on the Frame';
    // Streaming settings stay as configured but change only during a PC stream. Saved PC values
    // (PC unreachable) are read-only: there is nothing to write them to.
    const pcLocked = !streaming || !!saved;
    const streamLocked = !streaming || !!frameSaved;

    content.appendChild(node('div', 'Streaming', 'fw-section fw-section-break'));
    if (!streaming) content.appendChild(append(node('div', null, 'fw-cooling-status fw-stream-note'),
      node('span', null, 'fw-cooling-dot'),
      node('span', 'Not streaming. Showing your current settings; start streaming from your PC to change them.')));
    if (saved) content.appendChild(node('p', 'PC settings last read ' +
      new Date(saved.saved_at * 1000).toLocaleString() + ', while the PC was reachable.', 'fw-muted'));
    vrToggle('Multi-Link streaming', 'multilink', pc, pcReason,
      'Streams over the Wireless Adapter and Wi-Fi at the same time. Turn off to use a single link, ' +
      'which can help when one network is congested.', pcLocked);

    content.appendChild(node('div', 'Foveated Streaming', 'fw-section fw-section-break'));
    vrStepper('Foveated area', 'foveated_angle', pc, {min:-20, max:20, step:2, less:'More detail', more:'More area',
      format:v => v === 0 ? 'Default' : (v > 0 ? '+' : '') + v + '°'}, pcReason,
      'The sharp area that follows your gaze. Smaller gives it more detail; larger widens it.', pcLocked);
    vrToggle('Foveated sharpening', 'foveated_sharpening', frame, frameReason,
      'Sharpens the running application where you are looking.', streamLocked);
    vrToggle('Sharpen before encoding', 'encode_sharpening', pc, pcReason,
      'FidelityFX CAS sharpening on the PC before the stream is encoded.', pcLocked);
    if (pc?.encode_sharpening) vrStepper('Sharpening strength', 'encode_sharpening_strength', pc,
      {min:0, max:1, step:0.05, less:'Softer', more:'Sharper', format:v => v.toFixed(2)}, pcReason, '', pcLocked);
    vrChoice('Highlight foveated areas', 'highlight_foveated', frame, [[0, 'Off'], [1, 'On'], [2, 'Solid']],
      frameReason, 'Shows the foveated areas while you tune them.', streamLocked);

    content.appendChild(node('div', 'Eye Tracking', 'fw-section fw-section-break'));
    vrToggle('Eye tracking', 'eye_tracking', frame, frameReason, '', !!frameSaved);
    if (frame?.eye_tracking !== false) {
      vrChoice('Dominant eye', 'dominant_eye', frame, [[0, 'Left'], [1, 'Right']], frameReason,
        'Used for screenshots and spectator view.', !!frameSaved);
      vrToggle('Track dominant eye only', 'dominant_eye_only', frame, frameReason,
        'Eye tracking ignores the other eye.', !!frameSaved);
    }
    vrToggle('Share eye tracking with PC apps', 'share_eye_tracking', pc, pcReason,
      'Lets other apps on the PC read your eye tracking data.', pcLocked);
    vrToggle('Send tracking over OSC', 'osc', pc, pcReason,
      'For apps such as VRChat that read eye tracking over OSC.', pcLocked);
    if (pc?.osc) vrToggle('Include face tracking over OSC', 'osc_face', pc, pcReason, '', pcLocked);
  }
  const KIND_LABELS = {phone:'Phone', computer:'Computer', headset:'Headset', headphones:'Headphones',
    speaker:'Speaker', audio:'Audio', mouse:'Mouse', joystick:'Joystick', gamepad:'Controller',
    keyboard:'Keyboard', other:'Device', vr_headset:'VR headset', vr_controller:'VR controller',
    vr_tracker:'Tracker', vr_base_station:'Base station', haptic_vest:'bHaptics vest',
    haptic_arms:'bHaptics sleeves', haptic_hands:'bHaptics hands', haptic_feet:'bHaptics feet',
    haptic_face:'bHaptics face', haptic_glove:'bHaptics glove'};
  const KIND_GLYPHS = {phone:'phone', computer:'computer', headset:'headphones', headphones:'headphones',
    speaker:'speaker', audio:'speaker', mouse:'mouse', joystick:'gamepad', gamepad:'gamepad', keyboard:'keyboard',
    vr_headset:'vr_headset', vr_controller:'vr_controller', vr_tracker:'vr_tracker', vr_base_station:'vr_base_station',
    haptic_vest:'haptic_vest', haptic_arms:'haptic_arms', haptic_hands:'haptic_hands', haptic_feet:'haptic_feet',
    haptic_face:'haptic_face', haptic_glove:'haptic_glove'};
  const SIDE_LABELS = {left:'Left', right:'Right'};
  // The kind, side and power of a device: "bHaptics sleeves · Left · Connected · 64% ⚡".
  function deviceStatus(device, parts) {
    const status = node('span', null, 'fw-muted');
    status.textContent = parts.join(' · ');
    if (device.battery !== null && device.battery !== undefined) {
      status.appendChild(node('span', ' · '));
      status.appendChild(node('span', `${device.battery}%`, 'fw-battery' + (device.battery <= 20 && !device.charging ? ' fw-low' : '')));
    }
    // The Frame's own headset says exactly what its power is doing ("Plugged in · not charging").
    if (device.power) status.appendChild(node('span', ' · ' + device.power, device.charging ? 'fw-charging' : ''));
    else if (device.charging) status.appendChild(node('span', ' · Charging', 'fw-charging'));
    return status;
  }
  function deviceHead(device) {
    const parts = [KIND_LABELS[device.kind] || 'Device'];
    if (SIDE_LABELS[device.side]) parts.push(SIDE_LABELS[device.side]);
    return parts;
  }
  function vrRow(device) {
    const parts = deviceHead(device);
    if (device.source === 'pc') parts.push('On PC');
    parts.push(device.connected ? 'Connected' : 'Not connected');
    const text = append(node('div', null, 'fw-device-text'), node('span', device.name, 'fw-device-name'),
      deviceStatus(device, parts));
    const row = append(node('div', null, 'fw-device' + (device.kind.startsWith('haptic_') ? ' fw-haptic' : '')),
      glyph(KIND_GLYPHS[device.kind] || 'gamepad'), text);
    row.dataset.fwDevice = device.id;
    return row;
  }
  function deviceRow(device) {
    const text = node('div', null, 'fw-device-text');
    const parts = deviceHead(device);
    if (device.pairing) parts.push('Pairing…');
    else if (device.paired) parts.push(device.connected ? 'Connected' : 'Not connected');
    append(text, node('span', device.name, 'fw-device-name'), deviceStatus(device, parts));
    const buttons = node('div', null, 'fw-device-actions');
    const busy = device.busy || deviceWorking === device.id;
    const act = (label, name, cls = '') => action(label, () => {
      forgetConfirm = null; deviceRequest('device_action', {action:name, id:device.id}, device.id);
    }, cls, busy);
    if (forgetConfirm === device.id) {
      append(buttons, action('Cancel', () => { forgetConfirm = null; render(); }),
        act('Forget', 'forget', 'fw-danger'));
    } else if (device.pairing) {
      buttons.appendChild(act('Cancel', 'cancel_pair'));
    } else if (device.paired) {
      buttons.appendChild(device.connected ? act('Disconnect', 'disconnect') : act('Connect', 'connect', 'fw-primary'));
      buttons.appendChild(action('Forget', () => { forgetConfirm = device.id; render(); }, '', busy));
    } else {
      buttons.appendChild(act('Pair', 'pair', 'fw-primary'));
    }
    return append(node('div', null, 'fw-device' + (device.kind?.startsWith('haptic_') ? ' fw-haptic' : '')),
      glyph(KIND_GLYPHS[device.kind] || 'bluetooth'), text, buttons);
  }
  function renderDevices() {
    const status = devicesStatus;
    if (!status) { content.appendChild(node('p', 'Checking devices…', 'fw-muted')); return; }
    // VR hardware and controllers come from SteamVR and Steam Input, not Bluetooth, so they
    // are listed whether Bluetooth is on, off or unavailable.
    const vrSection = () => {
      if (!status.vr?.length) return;
      content.appendChild(node('div', 'VR & Controllers', 'fw-section fw-section-break'));
      for (const device of status.vr) content.appendChild(vrRow(device));
    };
    if (status.error || !status.available) {
      vrSection();
      append(content, append(node('div', null, 'fw-cooling-status fw-alert'),
        node('span', null, 'fw-cooling-dot'), node('span', 'Bluetooth is unavailable')),
        node('p', status.error || "Steam's Bluetooth service is not running.", 'fw-muted'));
      return;
    }
    // One header row: the Bluetooth switch on the left, search on the right.
    const power = switchInput(status.enabled, 'Bluetooth');
    power.addEventListener('change', () => { power.disabled = true; deviceRequest('set_bluetooth', {enabled:power.checked}); });
    const header = append(node('div', null, 'fw-device-header'),
      append(node('label', null, 'fw-switch-label'), power, node('span', 'Bluetooth')), node('span', null, 'fw-spacer'));
    if (status.enabled) {
      const search = iconAction('search', status.scanning ? 'Stop searching' : 'Search for devices',
        () => deviceRequest('devices_scan', {enabled:!status.scanning}), status.scanning ? 'fw-searching' : '');
      search.setAttribute('aria-pressed', status.scanning ? 'true' : 'false');
      header.appendChild(search);
    }
    content.appendChild(header);
    vrSection();
    if (!status.enabled) return;
    if (status.scanning) {
      content.appendChild(node('div', 'Nearby Devices', 'fw-section fw-section-break'));
      content.appendChild(node('p', status.nearby.length ? 'Put the device in pairing mode. ' +
        'If it shows a code, confirm it in the prompt Steam shows.' : 'Searching… put the device in pairing mode.', 'fw-muted'));
      for (const device of status.nearby) content.appendChild(deviceRow(device));
    }
    content.appendChild(node('div', 'Bluetooth Devices', 'fw-section fw-section-break'));
    if (!status.paired.length) content.appendChild(node('p', 'No paired devices yet. Tap search to find one.', 'fw-muted'));
    for (const device of status.paired) content.appendChild(deviceRow(device));
  }
  function renderThemeModal() {
    const backdrop = node('div', null, 'fw-confirm-backdrop');
    const dialog = node('div', null, 'fw-confirm fw-theme-dialog');
    dialog.setAttribute('role', 'dialog'); dialog.setAttribute('aria-modal', 'true');
    dialog.setAttribute('aria-label', 'Custom Themes');
    dialog.addEventListener('scroll', () => { themeModalScroll = dialog.scrollTop; });
    const closeThemes = () => {
      themeModalOpen = false; themeDraft = null; themeColorKey = ''; themeDeleteConfirm = '';
      render();
    };
    dialog.appendChild(dialogHead('Custom Themes', closeThemes, 'Close Custom Themes'));
    dialog.appendChild(node('p', 'Choose a saved theme to edit, or make a new one from the previewed colors.', 'fw-muted'));
    if (error) dialog.appendChild(node('p', error, 'fw-error'));
    const profiles = (snapshot.themes || []).filter(theme => theme.builtin === false);
    const list = node('div', null, 'fw-theme-grid');
    for (const profile of profiles) {
      const pick = action(profile.name, () => {
        themeDraft = {id:profile.id,name:profile.name,colors:{...THEME_DEFAULTS,...profile.colors}};
        themeColorKey = ''; themeDeleteConfirm = ''; render();
      }, 'fw-theme-card');
      pick.setAttribute('aria-pressed', String(themeDraft?.id === profile.id));
      list.appendChild(pick);
    }
    // "New theme" is the last card in the grid rather than a row of its own.
    const create = action('+ New theme', () => {
      const base = snapshot.themes?.find(theme => theme.id === (themePreview || currentTheme()));
      themeDraft = {id:null,name:'My theme',colors:{...THEME_DEFAULTS,...(base?.colors || {})}};
      themeColorKey = ''; themeDeleteConfirm = ''; render();
    }, 'fw-theme-card fw-theme-new', profiles.length >= 20);
    create.setAttribute('aria-label', 'New theme');
    create.setAttribute('aria-pressed', String(!!themeDraft && !themeDraft.id));
    list.appendChild(create);
    dialog.appendChild(list);
    if (themeDraft) {
      const name = field('Theme name', themeDraft.name, 'theme-name');
      name.maxLength = 40;
      name.addEventListener('input', () => {
        themeDraft.name = name.value;
        if (saveButton) saveButton.disabled = !name.value.trim();
      });
      let saveButton = null;
      dialog.appendChild(append(node('label', 'Name', 'fw-form'), name));
      const colors = node('div', null, 'fw-theme-colors');
      const gridSwatches = {};
      for (const [key,label] of Object.entries(THEME_LABELS)) {
        const color = action(null, () => { themeColorKey = themeColorKey === key ? '' : key; render(); }, 'fw-theme-color');
        color.setAttribute('aria-label', 'Pick ' + label + ' color');
        color.setAttribute('aria-pressed', String(themeColorKey === key));
        const swatch = gridSwatches[key] = node('span', null, 'fw-theme-swatch');
        swatch.style.backgroundColor = themeDraft.colors[key];
        append(color, swatch, node('span', label));
        colors.appendChild(color);
      }
      dialog.appendChild(colors);
      if (themeColorKey) {
        const key = themeColorKey;
        const picker = node('div', null, 'fw-color-picker');
        const sample = node('span', null, 'fw-theme-swatch');
        sample.style.backgroundColor = themeDraft.colors[key];
        picker.appendChild(append(node('div', null, 'fw-picker-head'),
          append(node('strong', THEME_LABELS[key] + ' color'), sample),
          action('Done', () => { themeColorKey = ''; render(); })));
        const presetGrid = node('div', null, 'fw-color-presets');
        const presets = ['#ffffff','#d4dbe2','#8a99a8','#303946',
          ...Array.from({length:12},(_,index)=>[30,58].map(light=>hslToHex(index*30,85,light))).flat()];
        for (const preset of presets) {
          // Presets keep the picker open so the sliders can fine-tune the choice.
          const choice = action(null, () => { themeDraft.colors[key] = preset; render(); }, 'fw-color-choice');
          choice.style.backgroundColor = preset;
          choice.setAttribute('aria-label', 'Choose color ' + preset);
          choice.setAttribute('aria-pressed', String(themeDraft.colors[key] === preset));
          presetGrid.appendChild(choice);
        }
        picker.appendChild(presetGrid);
        const values = hexToHsl(themeDraft.colors[key]);
        const sliders = node('div', null, 'fw-color-sliders');
        for (const [index,label,max] of [[0,'Hue',360],[1,'Intensity',100],[2,'Brightness',100]]) {
          const range = node('input'); range.type = 'range'; range.min = 0; range.max = max;
          range.value = values[index]; range.setAttribute('aria-label', label);
          range.addEventListener('pointerdown', holdRender);
          range.addEventListener('input', () => {
            values[index] = Number(range.value);
            const next = hslToHex(...values);
            themeDraft.colors[key] = next;
            sample.style.backgroundColor = next;
            gridSwatches[key].style.backgroundColor = next;
            applyTheme();
          });
          range.addEventListener('change', releaseRender);
          sliders.appendChild(append(node('label', null), node('span', label), range));
        }
        picker.appendChild(sliders);
        dialog.appendChild(picker);
      }
      const deleting = !!themeDraft.id && themeDeleteConfirm === themeDraft.id;
      dialog.appendChild(line(saveButton = action('Save', async () => {
        const draft = themeDraft;
        const saved = await request('save_theme', {id:draft.id,name:draft.name.trim(),colors:draft.colors});
        if (!saved) return;
        themePreview = draft.id || saved.themes?.at(-1)?.id || '';
        themeDraft = null; themeColorKey = ''; themeModalOpen = false; render();
      }, 'fw-primary', !themeDraft.name.trim()), action(deleting ? 'Confirm delete' : 'Delete', async () => {
        if (!deleting) { themeDeleteConfirm = themeDraft.id; render(); return; }
        const id = themeDraft.id;
        const deleted = await request('delete_theme', {id});
        if (!deleted) return;
        themePreview = ''; themeDraft = null; themeColorKey = ''; themeModalOpen = false;
        themeDeleteConfirm = ''; render();
      }, 'fw-danger', !themeDraft.id)));
    }
    panel.appendChild(append(backdrop, dialog));
    dialog.scrollTop = themeModalScroll;
  }
  function renderMoviePreview(movie) {
    const backdrop = node('div', null, 'fw-confirm-backdrop');
    const dialog = node('div', null, 'fw-confirm fw-video-dialog');
    dialog.setAttribute('role', 'dialog'); dialog.setAttribute('aria-modal', 'true');
    dialog.setAttribute('aria-label', 'Preview ' + movie.name);
    dialog.appendChild(dialogHead(movie.name, () => { moviePreviewId = ''; render(); }, 'Close preview'));
    // Re-attaching the same element in this task keeps playback going through a re-render.
    const fresh = previewVideo?.id !== movie.id;
    if (fresh) {
      const video = node('video'); video.controls = true; video.autoplay = true;
      video.playsInline = true; video.preload = 'metadata';
      const message = node('p', '', 'fw-error');
      const details = node('p', '', 'fw-muted');
      if (window.frameworkPreview) {
        message.textContent = 'Preparing preview…';
        window.frameworkPreview(movie, (url, failure) => {
          if (previewVideo?.id !== movie.id) return;
          if (failure) { message.textContent = failure; return; }
          message.textContent = '';
          video.src = url;
          video.play?.()?.catch?.(() => { message.textContent = 'Press play to preview this video.'; });
        });
      } else {
        video.src = window.frameworkPanel ? movie.file_url : movie.steam_url;
      }
      video.addEventListener('loadedmetadata', () => {
        if (!video.videoWidth || !video.videoHeight) return;
        const ratio = video.videoWidth / video.videoHeight;
        details.textContent = `${video.videoWidth} × ${video.videoHeight}` +
          (ratio < 1.65 || ratio > 1.9 ? ' · Steam may crop this on the startup screen. 16:9 is recommended.' : ' · Fits the startup screen.');
      });
      video.addEventListener('error', () => { message.textContent = 'This video could not play here.'; });
      previewVideo = {id:movie.id, video, message, details};
    }
    const {video, message, details} = previewVideo;
    append(dialog, video, details, message);
    panel.appendChild(append(backdrop, dialog));
    if (fresh && !window.frameworkPreview) video.play?.()?.catch?.(() => { message.textContent = 'Press play to preview this video.'; });
  }
  async function previewMovie(movie) {
    if (movie.source === 'Owned' && !movie.downloaded) {
      movieBusy = 'download'; render();
      const reply = await call('download_startup_movie', {id:movie.id}, 200000);
      movieBusy = '';
      if (!reply.ok) { setError(reply.error || 'Could not download video'); return; }
      customizationStatus = reply.value;
    }
    error = ''; moviePreviewId = movie.id; render();
  }
  async function setStartupMovie(id) {
    movieBusy = 'set'; render();
    const reply = await call('select_startup_movie', {id}, 20000);
    movieBusy = '';
    if (!reply.ok) { setError(reply.error || 'Could not set startup video'); return; }
    error = ''; customizationStatus = reply.value; movieChoice = id; render();
  }
  async function removeStartupMovie(movie) {
    if (movieRemoveConfirm !== movie.id) { movieRemoveConfirm = movie.id; render(); return; }
    movieBusy = 'remove'; render();
    const reply = await call('remove_startup_movie', {id:movie.id}, 20000);
    movieBusy = ''; movieRemoveConfirm = '';
    if (!reply.ok) { setError(reply.error || 'Could not remove video'); return; }
    error = ''; customizationStatus = reply.value;
    if (movie.source === 'Custom') movieChoice = 'default';
    render();
  }
  function renderMovieModal() {
    const backdrop = node('div', null, 'fw-confirm-backdrop');
    const dialog = node('div', null, 'fw-confirm fw-movie-dialog');
    dialog.setAttribute('role', 'dialog'); dialog.setAttribute('aria-modal', 'true');
    dialog.setAttribute('aria-label', 'Custom Boot Videos');
    dialog.addEventListener('scroll', () => { movieModalScroll = dialog.scrollTop; });
    dialog.appendChild(dialogHead('Custom Boot Videos', () => { movieModalOpen = false; movieImportChoice = ''; render(); },
      'Close Custom Boot Videos'));
    dialog.appendChild(node('p', 'Choose a folder on this Frame. Add its WebM videos to the startup list.', 'fw-muted'));
    if (error) dialog.appendChild(node('p', error, 'fw-error'));
    const folder = field('Folder under your home directory', movieFolderDraft, 'custom-boot-video-folder');
    folder.maxLength = 512;
    folder.addEventListener('input', () => { movieFolderDraft = folder.value; saveFolder.disabled = !folder.value.trim(); });
    let saveFolder = action('Save', async () => {
      movieBusy = 'folder'; render();
      const reply = await call('set_movie_folder', {path:movieFolderDraft.trim()}, 20000);
      movieBusy = '';
      if (!reply.ok) { setError(reply.error || 'Could not save video folder'); return; }
      error = ''; customizationStatus = reply.value; movieFolderDraft = reply.value.movie_folder; movieImportChoice = ''; render();
    }, 'fw-primary', !movieFolderDraft.trim() || !!movieBusy);
    saveFolder.setAttribute('aria-label', 'Save folder');
    const rescan = iconAction('refresh', 'Refresh videos', () => refreshCustomization());
    rescan.disabled = !!movieBusy;
    dialog.appendChild(append(node('label', 'Video folder', 'fw-form'), fieldRow(folder, saveFolder, rescan)));
    const status = customizationStatus || {};
    if (status.folder_error) dialog.appendChild(node('p', status.folder_error, 'fw-error'));
    if (movieFolderDraft !== status.movie_folder) {
      dialog.appendChild(node('p', 'Save the folder to see its videos.', 'fw-muted'));
    } else {
      dialog.appendChild(node('div', 'Videos in Folder', 'fw-section fw-section-break'));
      const found = status.importable || [];
      if (!found.length) dialog.appendChild(node('p', 'No WebM videos found in this folder yet.', 'fw-muted'));
      else {
        const list = node('div', null, 'fw-movie-options');
        list.setAttribute('role', 'listbox'); list.setAttribute('aria-label', 'Videos in custom folder');
        for (const item of found) {
          const choice = action(item.name + ' · ' + movieSize(item.bytes), () => {
            movieImportChoice = item.path; render();
          });
          choice.setAttribute('role', 'option');
          choice.setAttribute('aria-selected', String(movieImportChoice === item.path));
          list.appendChild(choice);
        }
        dialog.appendChild(list);
        const chosen = found.find(item => item.path === movieImportChoice);
        dialog.appendChild(line(action('Add and Preview', async () => {
          movieBusy = 'import'; render();
          const reply = await call('import_startup_movie', {path:chosen.path}, 30000);
          movieBusy = '';
          if (!reply.ok) { setError(reply.error || 'Video import failed'); return; }
          error = ''; customizationStatus = reply.value;
          const added = reply.value.movies?.find(movie => movie.filename === reply.value.imported_movie);
          if (added) { movieChoice = added.id; moviePreviewId = added.id; }
          render();
        }, 'fw-primary', !chosen || !!movieBusy)));
      }
    }
    const installed = (status.movies || []).filter(movie => movie.source === 'Custom');
    if (installed.length) {
      dialog.appendChild(node('div', 'Added Videos', 'fw-section fw-section-break'));
      for (const movie of installed) {
        const item = node('div', null, 'fw-movie-item');
        item.appendChild(node('strong', movie.name));
        const selected = !status.selection?.shuffle && status.selection?.id === '0' &&
          status.selection?.path === movie.steam_url;
        item.appendChild(line(action('Preview', () => previewMovie(movie), '', !!movieBusy),
          action('Set', () => setStartupMovie(movie.id), 'fw-primary',
            !!movieBusy || selected || !status.selection_available),
          ...(movie.managed ? [action(movieRemoveConfirm === movie.id ? 'Confirm remove' : 'Remove',
            () => removeStartupMovie(movie), 'fw-danger', !!movieBusy)] : [])));
        dialog.appendChild(item);
      }
    }
    dialog.appendChild(node('p', 'WebM (VP8, VP9 or AV1), up to 2 minutes, 1920 × 1200 and 80 MB. Longer clips extend the startup presentation.', 'fw-muted'));
    panel.appendChild(append(backdrop, dialog));
    dialog.scrollTop = movieModalScroll;
  }
  let splashRefreshing = false;
  async function refreshSplash() {
    if (splashRefreshing) return;
    splashRefreshing = true;
    const reply = await call('splash_status');
    splashRefreshing = false;
    if (!reply.ok) { setError(reply.error || 'Could not read splash images'); return; }
    const changed = JSON.stringify(splashStatus) !== JSON.stringify(reply.value);
    splashStatus = reply.value;
    if (!splashFolderDraft) splashFolderDraft = reply.value.folder;
    if (changed) render();
  }
  const splashPoll = setInterval(() => { if (splashModalOpen && !splashBusy) refreshSplash(); }, 3000);
  async function splashAction(name, arg) {
    splashBusy = true; render();
    const reply = await call(name, arg, 20000);
    splashBusy = false;
    if (!reply.ok) { setError(reply.error || 'Could not update splash image'); return; }
    error = ''; splashStatus = reply.value;
    splashFolderDraft = reply.value.folder;
    render();
  }
  function renderSplashModal() {
    const backdrop = node('div', null, 'fw-confirm-backdrop');
    const dialog = node('div', null, 'fw-confirm fw-movie-dialog');
    dialog.setAttribute('role', 'dialog'); dialog.setAttribute('aria-modal', 'true');
    dialog.setAttribute('aria-label', 'Splash Images');
    dialog.appendChild(dialogHead('Splash Images', () => { splashModalOpen = false; render(); }, 'Close Splash Images'));
    dialog.appendChild(node('p', 'Choose 2048 × 2048 PNG images for the Frame boot background or logo. SteamOS processes changes during boot; they may appear on the following boot.', 'fw-muted'));
    const folder = field('Folder under your home directory', splashFolderDraft, 'custom-splash-folder');
    folder.maxLength = 512;
    folder.addEventListener('input', () => { splashFolderDraft = folder.value; });
    const saveSplash = action('Save', () => splashAction('set_splash_folder', {path:folder.value.trim()}),
      'fw-primary', splashBusy || !splashFolderDraft.trim());
    saveSplash.setAttribute('aria-label', 'Save folder');
    folder.addEventListener('input', () => { saveSplash.disabled = splashBusy || !folder.value.trim(); });
    const rescan = iconAction('refresh', 'Refresh images', refreshSplash);
    rescan.disabled = splashBusy;
    dialog.appendChild(append(node('label', 'Image folder', 'fw-form'), fieldRow(folder, saveSplash, rescan)));
    if (splashStatus && splashFolderDraft === splashStatus.folder) {
      const images = splashStatus.images || [];
      dialog.appendChild(node('div', 'Images in Folder', 'fw-section fw-section-break'));
      if (!images.length) dialog.appendChild(node('p', 'No compatible PNG images found in this folder.', 'fw-muted'));
      else {
        const list = node('div', null, 'fw-movie-options');
        list.setAttribute('role', 'listbox'); list.setAttribute('aria-label', 'Splash images in folder');
        for (const item of images) {
          const pick = action(item.name + ' · ' + movieSize(item.bytes), () => { splashChoice = item.path; render(); });
          pick.setAttribute('role', 'option'); pick.setAttribute('aria-selected', String(splashChoice === item.path));
          list.appendChild(pick);
        }
        dialog.appendChild(list);
        const chosen = images.find(item => item.path === splashChoice);
        if (chosen && window.frameworkPanel) {
          const img = node('img', null, 'fw-splash-preview'); img.src = chosen.file_url; img.alt = chosen.name;
          dialog.appendChild(img);
        }
        dialog.appendChild(line(
          action('Set background', () => splashAction('set_splash_image', {slot:'background', path:chosen.path}),
            'fw-primary', splashBusy || !chosen),
          action('Set logo', () => splashAction('set_splash_image', {slot:'logo', path:chosen.path}),
            'fw-primary', splashBusy || !chosen)));
      }
      for (const [slot, label] of [['background', 'Background'], ['logo', 'Logo']]) {
        const installed = splashStatus.slots?.[slot];
        dialog.appendChild(line(node('span', label + ': ' + (installed?.installed ? 'custom image installed' : 'stock image')),
          node('span', null, 'fw-spacer'),
          action('Restore', () => splashAction('restore_splash_image', {slot}), '', splashBusy || !installed?.managed)));
      }
    } else if (splashStatus) dialog.appendChild(node('p', 'Save the folder to see its images.', 'fw-muted'));
    panel.appendChild(append(backdrop, dialog));
  }
  function movieSize(bytes) { return bytes >= 1048576 ? (bytes / 1048576).toFixed(1) + ' MB' : Math.ceil(bytes / 1024) + ' KB'; }
  function currentMovieLabel(status) {
    const selection = status.selection;
    if (!status.selection_available || !selection) return '';
    if (selection.shuffle) return 'Steam is shuffling startup videos';
    if (selection.id !== '0')
      return status.movies?.find(movie => movie.item_id === selection.id)?.name || 'A Steam Points Shop video';
    if (selection.path) return status.movies?.find(movie => movie.steam_url === selection.path)?.name || 'Custom video';
    return 'Steam default';
  }
  function renderCustomization() {
    const themeHeading = node('div', null, 'fw-section-row');
    themeHeading.appendChild(node('div', 'Themes', 'fw-section'));
    const systemWide = snapshot.config.modules.customization?.system_wide === true;
    const wide = switchInput(systemWide, 'Apply System-Wide');
    wide.addEventListener('change', async () => {
      wide.disabled = true;
      if (await request('set_system_theme', {enabled:wide.checked})) setTimeout(refreshCustomization, 2500);
    });
    themeHeading.appendChild(append(node('label', null, 'fw-switch-label fw-system-wide'), wide,
      node('span', 'Apply System-Wide')));
    content.appendChild(themeHeading);
    const cards = node('div', null, 'fw-theme-grid');
    const selected = themePreview || currentTheme();
    for (const theme of snapshot.themes || []) {
      const pick = action(null, () => { themeDraft = null; themeDeleteConfirm = ''; themePreview = theme.id; render(); }, 'fw-theme-card');
      pick.setAttribute('aria-pressed', String(theme.id === selected));
      pick.setAttribute('aria-label', 'Preview ' + theme.name + ' theme');
      pick.appendChild(node('strong', theme.name));
      const swatches = node('span', null, 'fw-theme-swatches');
      for (const color of [theme.colors?.surface || '#111e2c', theme.colors?.blue || '#30b9ff',
                           theme.colors?.accent || '#a675ff']) {
        const swatch = node('span', null, 'fw-theme-swatch');
        swatch.style.backgroundColor = color;
        swatches.appendChild(swatch);
      }
      pick.appendChild(swatches); cards.appendChild(pick);
    }
    content.appendChild(cards);
    content.appendChild(line(action('Apply', async () => {
      const theme = themePreview;
      if (!theme) return;
      themePreview = '';
      await request('set_theme', {theme});
    }, 'fw-primary', !themePreview || themePreview === currentTheme() || !!themeDraft),
      action('Cancel', () => { themePreview = ''; themeDraft = null; themeDeleteConfirm = ''; render(); }, '', !themePreview && !themeDraft),
      node('span', null, 'fw-spacer'), action('Custom Themes', () => {
      themeModalOpen = true; themeModalScroll = 0; themeDraft = null; render();
    })));

    content.appendChild(node('div', 'Startup Videos', 'fw-section fw-section-break'));
    if (customizationStatus?.error) content.appendChild(node('p', customizationStatus.error, 'fw-error'));
    else if (!customizationStatus) content.appendChild(node('p', 'Finding local videos…', 'fw-muted'));
    else {
      const status = customizationStatus;
      const movies = status.movies || [];
      const current = currentMovieLabel(status);
      content.appendChild(node('p', current ? 'Now playing at startup: ' + current :
        status.selection_error || 'Steam startup settings are unavailable.', 'fw-muted fw-movie-current'));
      const chosen = movies.find(movie => movie.id === movieChoice);
      const picker = node('div', null, 'fw-movie-picker');
      const toggle = action((chosen?.name || 'Steam default') + ' ▾', () => {
        movieDropdownOpen = !movieDropdownOpen; render();
      }, 'fw-movie-toggle');
      toggle.setAttribute('aria-label', 'Startup video picker');
      toggle.setAttribute('aria-expanded', String(movieDropdownOpen));
      picker.appendChild(toggle);
      if (movieDropdownOpen) {
        const options = node('div', null, 'fw-movie-options');
        options.setAttribute('role', 'listbox');
        const option = item => {
          const isCurrent = item.id === 'default' ? current === 'Steam default' :
            item.source === 'Owned' ? item.item_id === status.selection?.id :
            !!item.steam_url && item.steam_url === status.selection?.path && status.selection?.id === '0';
          const choice = action(item.name + (isCurrent ? ' · current' :
            item.source === 'Owned' && !item.downloaded ? ' · download' : ''),
            () => { movieChoice = item.id; movieDropdownOpen = false; movieRemoveConfirm = ''; render(); });
          choice.setAttribute('role', 'option');
          choice.setAttribute('aria-selected', String(movieChoice === item.id));
          options.appendChild(choice);
        };
        option({id:'default', name:'Steam default'});
        movies.filter(movie => movie.source === 'Custom').forEach(option);
        const owned = movies.filter(movie => movie.source === 'Owned');
        if (owned.length) {
          options.appendChild(node('div', 'Owned on Steam', 'fw-movie-group'));
          owned.forEach(option);
        }
        const builtIn = movies.filter(movie => !movie.selectable);
        if (builtIn.length) {
          options.appendChild(node('div', 'Steam clips · preview only', 'fw-movie-group'));
          builtIn.forEach(option);
        }
        picker.appendChild(options);
      }
      content.appendChild(picker);
      if (status.owned_error) content.appendChild(node('p', status.owned_error, 'fw-muted'));
      const owned = chosen?.source === 'Owned';
      const selection = status.selection || {};
      const inUse = !selection.shuffle && (owned ? selection.id === chosen.item_id :
        selection.id === '0' && selection.path === (chosen?.steam_url || ''));
      const removable = !!chosen?.managed || owned && chosen.downloaded;
      const removing = removable && movieRemoveConfirm === chosen.id;
      const busy = !!movieBusy;
      content.appendChild(line(
        action(movieBusy === 'download' ? 'Downloading…' : owned && !chosen.downloaded ? 'Download and Preview' : 'Preview',
          () => previewMovie(chosen), '', !chosen || busy),
        action('Set', () => setStartupMovie(movieChoice), 'fw-primary',
          busy || !status.selection_available || (!!chosen && (!chosen.selectable || owned && !chosen.downloaded)) || inUse),
        ...(removable ? [action(removing ? 'Confirm remove' : owned ? 'Remove download' : 'Remove', async () => {
          await removeStartupMovie(chosen);
        }, 'fw-danger', busy)] : []), node('span', null, 'fw-spacer'),
        action('Custom Boot Videos', () => {
          movieFolderDraft = status.movie_folder || '~/Documents/FrameWork/Boot_Videos'; movieImportChoice = '';
          movieModalScroll = 0; movieModalOpen = true; render();
        })));
      if (owned) content.appendChild(node('p', chosen.downloaded ?
        'Downloaded from your Steam Points Shop items.' :
        'Owned on Steam. Download it to preview locally, then Set it for startup.', 'fw-muted'));
      content.appendChild(node('p', 'For a screen-filling result, use a 16:9 video such as 1920 × 1080. Wider videos may be cropped. Steam plays the set video on its next startup.', 'fw-muted'));
    }

    content.appendChild(node('div', 'Splash Images', 'fw-section fw-section-break'));
    content.appendChild(line(action('Customize Splash Images', () => {
      splashModalOpen = true; splashStatus = null; splashChoice = ''; splashFolderDraft = '';
      render(); refreshSplash();
    })));
    content.appendChild(node('p', 'The splash image appears before Steam’s startup video. Background and logo changes need a later boot to appear.', 'fw-muted'));
    content.appendChild(node('p', 'Controller laser pointer styles are not customizable: SteamVR has no system-wide override on this Frame.', 'fw-muted'));
  }
  function renderSettings() {
    if (snapshot.recovered) content.appendChild(node('p',
      'Configuration recovery: check saved content before changing settings.', 'fw-error'));
    if (customizationEnabled()) {
      content.appendChild(node('div', 'Directories', 'fw-section fw-section-break'));
      const root = field('Root directory', contentRoot(), 'frame-content-root');
      root.maxLength = 480; root.setAttribute('aria-label', 'Root directory');
      const save = action('Save', () => request('set_content_folders', {frame_root: root.value.trim().replace(/\/+$/, ''),
        pc_transfer_folder: snapshot.config.modules.customization?.pc_transfer_folder || '~/Documents/FrameWork/Transfer'}));
      save.setAttribute('aria-label', 'Save root directory');
      content.appendChild(append(node('label', null, 'fw-row'), node('span', 'Root'), fieldRow(root, save)));
      content.appendChild(node('p', 'Transfer, Logs, Boot_Videos and Splash_Images are kept inside this folder.', 'fw-muted'));
    }
    content.appendChild(node('div', 'Modules', 'fw-section fw-section-break'));
    for (const [id, label, enabled] of [
      ['dock_folders', 'Apps', appsEnabled()],
      ['cooling', 'Cooling', coolingEnabled()],
      ['diagnostics', 'Diagnostics', diagnosticsEnabled()],
      ['devices', 'Devices', devicesEnabled()],
      ['customization', 'Customization', customizationEnabled()],
      ['tweaks', 'Tweaks', tweaksEnabled()],
      ['control_strip', 'Control Bar', stripEnabled()],
    ]) {
      const toggle = switchInput(enabled, `Enable ${label} module`);
      toggle.addEventListener('change', () => {
        toggle.disabled = true;
        request('set_module_enabled', {module_id:id,enabled:toggle.checked});
      });
      append(content, append(node('label', null, 'fw-row'), toggle, node('span', label)));
    }
    content.appendChild(node('div', 'Consolidation', 'fw-section fw-section-break'));
    const checkbox = switchInput(!!dock().hide_grouped_icons, 'Hide assigned original icons');
    checkbox.addEventListener('change', () => { const enabled = checkbox.checked; checkbox.disabled = true;
      request('set_consolidation', {enabled}); });
    append(content, append(node('label', null, 'fw-row'), checkbox,
      node('span', 'Hide original icons for assigned apps')));
    if (stripEnabled()) {
      const trayToggle = switchInput(snapshot.config.modules.control_strip?.hide_tray !== false,
        'Hide Migrated System Tools');
      trayToggle.addEventListener('change', () => { const enabled = trayToggle.checked; trayToggle.disabled = true;
        request('set_strip_hide_tray', {enabled}); });
      append(content, append(node('label', null, 'fw-row'), trayToggle,
        node('span', 'Hide Migrated System Tools')));
    }
    content.appendChild(node('div', 'Interface', 'fw-section fw-section-break'));
    const sounds = switchInput(dock().sound_enabled !== false, 'Interface sounds');
    sounds.addEventListener('change', async () => {
      const enabled = sounds.checked;
      sounds.disabled = true;
      const result = await request('set_sounds', {enabled});
      if (result && enabled) playSound('tab');
    });
    append(content, append(node('label', null, 'fw-row'), sounds,
      node('span', 'Interface Sounds')));
    const iconRow = node('div', null, 'fw-compact-row');
    iconRow.appendChild(node('span', 'Icon Size', 'fw-grow'));
    const iconSize = dock().icon_size || 'medium';
    for (const [size, label] of [['small','S'],['medium','M'],['large','L']]) {
      const choice = action(null, () => request('set_icon_size', {size}), 'fw-icon-size');
      choice.setAttribute('aria-label', `${size[0].toUpperCase() + size.slice(1)} icons`);
      choice.setAttribute('aria-pressed', String(iconSize === size));
      choice.appendChild(append(node('span', null, `fw-size-example fw-size-example-${size}`),
        node('span', label, 'fw-size-example-label')));
      iconRow.appendChild(choice);
    }
    content.appendChild(iconRow);
    if (window.frameworkPanel) {
      const native = window.frameworkPanel;
      content.appendChild(node('div', 'Panel Size and Position', 'fw-section fw-section-break'));
      const textRow = node('div', null, 'fw-compact-row');
      const textLabel = node('span', 'Text Size', 'fw-grow');
      const down = action('↓', () => native.zoom(0.9), 'fw-compact');
      const up = action('↑', () => native.zoom(1.1), 'fw-compact');
      down.setAttribute('aria-label', 'Decrease text size'); up.setAttribute('aria-label', 'Increase text size');
      append(content, append(textRow, textLabel, down, up));
      content.appendChild(line(action('Reset Panel', () => native.reset())));
    }
    if (!window.FrameWorkDesktop) {
      const exit = action('Exit FrameWork', () => { exitConfirm = true; render(); }, 'fw-danger');
      content.appendChild(line(exit));
    }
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
    content.appendChild(node('p', 'FrameWork 1.0.21', 'fw-muted'));
  }
  function render() {
    if (renderHeld && visible) { renderPending = true; return; }
    applyTheme();
    applyIconSize();
    if (previewVideo && (!visible || page !== 'customization' || previewVideo.id !== moviePreviewId)) {
      previewVideo.video.pause?.(); previewVideo.video.removeAttribute?.('src'); previewVideo.video.load?.();
      previewVideo = null;
    }
    panel.style.display = visible ? 'flex' : 'none';
    if (!visible) return;
    const scroll = renderedPage === page ? content?.scrollTop || 0 : 0;
    const pickerScroll = pickerListElement?.scrollTop || 0;
    panel.replaceChildren();
    const withStrip = stripEnabled() && !!snapshot;
    const looseStrip = withStrip && !!window.frameworkPanel?.stripDetached;
    panel.className = (withStrip ? 'fw-with-strip' : '') + (looseStrip ? ' fw-strip-detached' : '');
    stripElement = withStrip ? panel.appendChild(renderStrip()) : null;
    const body = node('div', null, 'fw-body');
    panel.appendChild(body);
    coolingLiveElement = null; coolingDetailElement = null; diagnosticsElement = null; pickerListElement = null;
    content = node('div', null, 'fw-content');
    renderedPage = page;
    body.appendChild(content);
    const rail = node('nav', null, 'fw-rail');
    rail.setAttribute('aria-label', 'FrameWork sections');
    const appsTab = appsEnabled() ? iconAction('apps', 'Apps', () => {
      leavePage(); page = 'home'; moduleClosed = false; error = ''; appPickerOpen = false; locationOpen = false; render();
    }, 'fw-rail-tab' + (['home','add','edit','folder_edit'].includes(page) ? ' fw-active' : ''), 'tab') : null;
    appsTab?.setAttribute('aria-current', ['home','add','edit','folder_edit'].includes(page) ? 'page' : 'false');
    const coolingTab = coolingEnabled() ? iconAction('fan', 'Cooling', () => {
      leavePage(); page = 'cooling'; moduleClosed = false; error = ''; render(); refreshCooling();
    }, 'fw-rail-tab' + (page === 'cooling' ? ' fw-active' : ''), 'tab') : null;
    coolingTab?.setAttribute('aria-current', page === 'cooling' ? 'page' : 'false');
    const diagnosticsTab = diagnosticsEnabled() ? iconAction('heartbeat', 'Diagnostics', () => {
      leavePage(); page = 'diagnostics'; moduleClosed = false; error = ''; render(); refreshDiagnostics();
    }, 'fw-rail-tab' + (page === 'diagnostics' ? ' fw-active' : ''), 'tab') : null;
    diagnosticsTab?.setAttribute('aria-current', page === 'diagnostics' ? 'page' : 'false');
    const devicesTab = devicesEnabled() ? iconAction('bluetooth', 'Devices', () => {
      leavePage(); page = 'devices'; moduleClosed = false; error = ''; render(); refreshDevices();
    }, 'fw-rail-tab' + (page === 'devices' ? ' fw-active' : ''), 'tab') : null;
    devicesTab?.setAttribute('aria-current', page === 'devices' ? 'page' : 'false');
    const customizationTab = customizationEnabled() ? iconAction('palette', 'Customization', () => {
      leavePage(); page = 'customization'; moduleClosed = false; error = ''; render(); refreshCustomization();
    }, 'fw-rail-tab' + (page === 'customization' ? ' fw-active' : ''), 'tab') : null;
    customizationTab?.setAttribute('aria-current', page === 'customization' ? 'page' : 'false');
    const tweaksTab = tweaksEnabled() ? iconAction('wrench', pcStuck() ? 'Tweaks: PC Desktop needs attention' : 'Tweaks', () => {
      leavePage(); page = 'tweaks'; moduleClosed = false; error = ''; repairConfirm = false; render(); refreshTweaks();
    }, 'fw-rail-tab' + (page === 'tweaks' ? ' fw-active' : '') + (pcStuck() ? ' fw-attention' : ''), 'tab') : null;
    tweaksTab?.setAttribute('aria-current', page === 'tweaks' ? 'page' : 'false');
    const settingsTab = iconAction('gear', 'FrameWork settings', () => {
      leavePage(); page = 'manage'; moduleClosed = false; error = ''; exitConfirm = false; render();
    }, 'fw-rail-tab fw-rail-bottom' + (page === 'manage' ? ' fw-active' : ''), 'tab');
    settingsTab.setAttribute('aria-current', page === 'manage' ? 'page' : 'false');
    append(rail, ...(appsTab ? [appsTab] : []), ...(coolingTab ? [coolingTab] : []),
      ...(diagnosticsTab ? [diagnosticsTab] : []), ...(devicesTab ? [devicesTab] : []),
      ...(customizationTab ? [customizationTab] : []),
      ...(tweaksTab ? [tweaksTab] : []), settingsTab);
    body.appendChild(rail);
    bodyElement = body; looseStripNow = looseStrip;
    reportLayout(body, looseStrip);
    if (moduleClosed) {
      body.classList.add('fw-module-closed');
      content.style.display = 'none';
      return;
    }
    const header = node('div', null, 'fw-head');
    const title = node('span', page === 'home' ? 'Apps' : page === 'manage' ? 'Settings' : page === 'cooling' ? 'Cooling' :
      page === 'diagnostics' ? 'Diagnostics' : page === 'tweaks' ? 'Tweaks' : page === 'devices' ? 'Devices' :
      page === 'customization' ? 'Customization' :
      page === 'add' ? 'Add' : page === 'edit' ? 'Customize app' :
        page === 'folder_edit' ? 'Folder settings' : '', 'fw-head-title');
    diagnosticsTimeElement = page === 'diagnostics' ? node('span', '', 'fw-head-time') : null;
    if (diagnosticsTimeElement) header.classList.add('fw-diagnostics-head');
    const appPage = ['home','add','edit','folder_edit'].includes(page);
    const back = appPage && page !== 'home' ? iconAction('back', 'Back to Apps', () => { page = 'home'; render(); }, '', 'tab') : null;
    const lock = iconAction(layoutUnlocked ? 'unlock' : 'lock',
      layoutUnlocked ? 'Lock layout' : 'Unlock layout', () => {
        layoutUnlocked = !layoutUnlocked; selected = null; render();
      });
    lock.classList.add('fw-state');
    if (!layoutUnlocked) lock.classList.add('fw-on');
    lock.setAttribute('aria-pressed', String(!layoutUnlocked));
    const add = iconAction('plus', 'Add app or folder', () => { page = 'add'; addMode = 'app'; addChoice = ''; addName = ''; addIcon = null; resetIconPicker(); error = ''; appPickerOpen = false; locationOpen = false; render(); }, 'fw-tab' + (page === 'add' ? ' fw-active' : ''), 'tab');
    const close = iconAction('close', 'Close ' + title.textContent + ' module', () => {
      leavePage(); moduleClosed = true; render();
    }, '', 'close');
    append(header, ...(back ? [back] : []), title, ...(diagnosticsTimeElement ? [diagnosticsTimeElement] : []),
      ...(appPage ? [lock, add] : []), close);
    content.appendChild(header);
    updateDiagnosticsTime();
    content.appendChild(node('div', null, 'fw-home-divider'));
    if (error) content.appendChild(node('p', error, 'fw-error'));
    if (!snapshot) { content.appendChild(node('p', 'Connecting to FrameWork…')); return; }
    if (page === 'manage') renderSettings();
    else if (page === 'cooling') renderCooling();
    else if (page === 'diagnostics') renderDiagnostics();
    else if (page === 'tweaks') renderTweaks();
    else if (page === 'devices') renderDevices();
    else if (page === 'customization') renderCustomization();
    else if (page === 'add') renderAdd();
    else if (page === 'edit') renderEdit();
    else if (page === 'folder_edit') renderFolderEdit();
    else renderHome();
    if (page === 'customization' && themeModalOpen) renderThemeModal();
    if (page === 'customization' && movieModalOpen) renderMovieModal();
    if (page === 'customization' && splashModalOpen) renderSplashModal();
    if (page === 'customization' && moviePreviewId) {
      const movie = customizationStatus?.movies?.find(item => item.id === moviePreviewId);
      if (movie) renderMoviePreview(movie);
    }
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
    stopped = true; clearInterval(watchdog); clearInterval(coolingPoll); clearInterval(diagnosticsPoll); clearInterval(tweaksPoll); clearInterval(devicesPoll); clearInterval(stripPoll); clearInterval(splashPoll);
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
  // The native panel draws one page onto its OpenVR surfaces. It needs to know when most of
  // the page is deliberately empty, and where a detached Control Bar ends and the panel begins.
  let reportedLayout = '', bodyElement = null, looseStripNow = false;
  function reportLayout(body, looseStrip) {
    const native = window.frameworkPanel;
    if (!native?.layout) return;
    const ratio = window.devicePixelRatio || 1;
    const split = looseStrip && stripElement ? {
      strip: Math.round(stripElement.getBoundingClientRect().bottom * ratio),
      body: Math.round(body.getBoundingClientRect().top * ratio)} : {strip:0, body:0};
    const next = JSON.stringify({sparse:moduleClosed, ...split});
    if (next === reportedLayout) return;
    reportedLayout = next; native.layout(moduleClosed, split.strip, split.body);
  }
  window.addEventListener?.('fw-panel-state', onPanelState);
  const api = {receive,receiveState,toggleMenu,openPage,refreshTweaks,dispose,close:() => { if (visible) hide(); },
    heartbeat:() => { lease = Date.now(); }};
  window.FrameWorkUI = api;
  call('get_state').then(r => { if (r.ok) receiveState(r.value); });
})();
