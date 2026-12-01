import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';

const source = readFileSync(new URL('../modules/dock_folders/bar.js', import.meta.url), 'utf8');
const start = source.indexOf('  function button(title, click) {');
const end = source.indexOf('  function removeOwnedButtons()', start);
assert.ok(start >= 0 && end > start);

test('bar control uses FrameWork tooltip and clears focus after toggle', async () => {
  let element;
  const document = { createElement(tag) {
    element = {tag, attrs: new Map(), handlers: new Map(), children: [], blurred: false,
      setAttribute(name, value) { this.attrs.set(name, String(value)); },
      appendChild(child) { this.children.push(child); },
      addEventListener(name, callback) { this.handlers.set(name, callback); },
      blur() { this.blurred = true; }};
    return element;
  }};
  let open = null, sounds = 0;
  const button = new Function('document', 'addOwn', 'logo', 'setMenuOpen', 'menuOpen', 'playToggleSound',
    source.slice(start, end) + '\nreturn button;')(
      document, node => node, () => ({}), value => { open = value; }, false,
      () => { sounds++; });
  const control = button('FrameWork', async () => ({ok:true,value:{ok:true,open:false}}));
  assert.equal(control.tag, 'div');
  assert.equal(control.title, 'FrameWork');
  assert.equal(control.attrs.get('data-tooltip-text'), 'FrameWork');
  assert.equal(control.attrs.get('aria-label'), 'FrameWork');
  control.handlers.get('click')();
  await new Promise(setImmediate);
  assert.equal(control.blurred, true);
  assert.equal(open, false);
  assert.equal(sounds, 1);
});

test('FrameWork taskbar entry remains available when Apps is disabled', () => {
  const renderStart = source.indexOf('  function render() {');
  const renderEnd = source.indexOf('  function canHide()', renderStart);
  assert.ok(renderStart >= 0 && renderEnd > renderStart);
  const mounted = [], calls = [];
  const root = {isConnected:true, children:[{hasAttribute:() => false}, {hasAttribute:() => false}],
    insertBefore(node) { mounted.push(node); }};
  const testRender = new Function('root', 'current', 'restoreAll', 'removeOwnedButtons',
    'button', 'call', 'showProgramIcons', 'candidates', 'canHide', 'assignedKeys',
    'covered', 'hideTarget', 'trayButtons', 'reportTray', 'hideTray', 'systemIcons',
    'let stopped = false, mountedMenu = null;\n' + source.slice(renderStart, renderEnd) +
    '\nrender(); return mountedMenu;');
  const menu = {title:'FrameWork'};
  const result = testRender(root, {enabled:false,hide_grouped_icons:true},
    () => calls.push('restore'), () => calls.push('remove'), () => menu,
    () => {}, () => calls.push('programs'), new Map(), () => false,
    () => new Set(), () => false, () => {}, () => ({}), () => {}, () => {}, () => ({}));
  assert.equal(result, menu);
  assert.deepEqual(mounted, [menu]);
  assert.deepEqual(calls, ['remove','restore']);
});

test('the button draws FrameWork\'s icon: grey when off, the theme\'s blue/purple when on', () => {
  const css = source.slice(source.indexOf('const CSS = `'), source.indexOf('`;', source.indexOf('const CSS = `')));
  assert.match(css, /\.fw-bar-button\{--fw-icon-face:#17283b;--fw-icon-blue:var\(--fw-puzzle-off\);--fw-icon-accent:var\(--fw-puzzle-off\)/);
  assert.match(css, /\[aria-pressed="true"\]\{--fw-icon-blue:var\(--fw-theme-blue,#30b9ff\);--fw-icon-accent:var\(--fw-theme-accent,#9d66ff\)/);
  assert.match(css, /\[aria-pressed="true"\] \.fw-bar-logo\{filter:drop-shadow/);
  assert.match(source, /call\('framework_icon'\)/, 'asked of the service, from native/framework.svg');
});

// drawIcon as written in bar.js (and, the same, in the panel's ui/03-widgets.js).
const DRAWN = '    return svg;\n  }\n';
const drawSource = text => text.slice(text.indexOf('  let iconCopies = 0;'), text.indexOf(DRAWN, text.indexOf('  function drawIcon(')) + DRAWN.length);

test('drawIcon: one copy in bar.js and the panel; role colours as variables, ids its own', () => {
  const panel = readFileSync(new URL('../modules/dock_folders/ui/03-widgets.js', import.meta.url), 'utf8');
  assert.ok(drawSource(source).includes('function drawIcon(svg, tree)'));
  assert.equal(drawSource(panel), drawSource(source), 'bar.js and ui/03-widgets.js draw the icon alike');
  const make = tag => ({tag, attributes:new Map(), children:[],
    setAttribute(name, value) { this.attributes.set(name, value); }, appendChild(child) { this.children.push(child); }});
  const document = {createElementNS:(_ns, tag) => make(tag)};
  const drawIcon = new Function('document', drawSource(source) + '\nreturn drawIcon;')(document);
  const tree = ['svg', {viewBox:'0 0 64 64', fill:'none'}, [
    ['defs', {}, [['linearGradient', {id:'fw'}, [['stop', {offset:'0', 'stop-color':'#30b9ff'}, []], ['stop', {offset:'1', 'stop-color':'#9d66ff'}, []]]]]],
    ['path', {d:'M0 0H64', fill:'#17283b', stroke:'url(#fw)'}, []],
    ['use', {href:'#fw'}, []],
    ['path', {d:'M1 1', fill:'#ff8800', stroke:'#dfcaff'}, []],
    ['path', {d:'M2 2H8', fill:'#101c2b'}, []]]];
  const first = drawIcon(make('svg'), tree), second = drawIcon(make('svg'), tree);
  assert.equal(first.attributes.get('fill'), 'none', 'what the root sets, its children inherit');
  const [defs, ring, use, other, background] = first.children;
  const gradient = defs.children[0];
  assert.match(gradient.attributes.get('id'), /^fw-fwi\d+$/);
  assert.notEqual(gradient.attributes.get('id'), second.children[0].children[0].attributes.get('id'), 'each copy its own ids');
  assert.equal(ring.attributes.get('stroke'), `url(#${gradient.attributes.get('id')})`);
  assert.equal(use.attributes.get('href'), '#' + gradient.attributes.get('id'));
  assert.equal(gradient.children[0].attributes.get('stop-color'), 'var(--fw-icon-blue,#30b9ff)');
  assert.equal(gradient.children[1].attributes.get('stop-color'), 'var(--fw-icon-accent,#9d66ff)');
  assert.equal(ring.attributes.get('fill'), 'var(--fw-icon-face,#17283b)');
  assert.equal(other.attributes.get('fill'), '#ff8800', 'other colours as drawn');
  assert.equal(other.attributes.get('stroke'), 'var(--fw-icon-edge,#dfcaff)');
  assert.equal(background.attributes.get('fill'), 'var(--fw-icon-background,#101c2b)');
});

test('tray buttons are found by tooltip, hidden only with the menu mounted, and pressed in place', () => {
  const start = source.indexOf('  const TRAY = {');
  const end = source.indexOf('  function restoreAll()', start) > 0 ? source.indexOf('  function restoreAll()', start)
    : source.indexOf('  function scan()', start);
  assert.ok(start >= 0 && end > start);
  const fiberFor = (tooltip, active = false) => ({memoizedProps:{}, return:{memoizedProps:{tooltip, active}, return:null}});
  const makeButton = (tooltip, active) => {
    const style = new Map();
    return {isConnected:true, clicked:0, attrs:new Map(), __reactFiber$x:fiberFor(tooltip, active),
      closest:() => null, querySelector:() => null, click() { this.clicked++; }, removeAttribute(name) { this.attrs.delete(name); },
      style:{setProperty:(k, v) => style.set(k, v), removeProperty:k => style.delete(k), get display() { return style.get('display'); }}};
  };
  const room = makeButton('Toggle Room View', true), play = makeButton('Playspace Menu'),
    stream = makeButton('Streaming from Desk-PC'), launch = makeButton('Launch Program');
  let buttons = [launch, room, play, stream];
  const document = {querySelectorAll: () => buttons};
  const calls = [], hidden = new Map([[play, {value:'', priority:''}]]);
  let scheduled = 0;
  const api = new Function('document', 'call', 'hidden', 'schedule', 'setTimeout', 'lastError',
    source.slice(start, end) + '\nreturn {trayButtons, reportTray, pressTray};')(
      document, (action, arg) => calls.push([action, arg]), hidden, () => scheduled++, fn => fn(), '');
  const found = api.trayButtons();
  assert.deepEqual(Object.keys(found).sort(), ['playspace', 'room_view', 'streaming']);
  assert.equal(found.room_view.active, true);
  const idleStream = makeButton('Streaming Status');
  buttons = [launch, room, play, idleStream];
  assert.equal(api.trayButtons().streaming.node, idleStream,
    'Steam keeps the streaming tray button when the stream becomes idle');
  buttons = [launch, room, play, stream];
  api.reportTray(found);
  assert.deepEqual(calls[0], ['tray', {room_view:{present:true, active:true, label:'', icon:[]},
    playspace:{present:true, active:false, label:'', icon:[]},
    streaming:{present:true, active:false, label:'Streaming from Desk-PC', icon:[]}}]);
  api.reportTray(found);
  assert.equal(calls.length, 1, 'unchanged tray state is not re-sent');
  assert.equal(api.pressTray('playspace'), true);
  assert.equal(play.clicked, 1);
  assert.ok(!hidden.has(play), 'a hidden button is shown for the click');
  assert.equal(scheduled, 1, 'and hidden again by the next scan');
  assert.equal(api.pressTray('launch'), false, 'only the three known buttons can be pressed');
  assert.equal(launch.clicked, 0);
});

test("Steam's clock, battery, Wi-Fi, volume and notification icons hide only for items the Command Bar shows", () => {
  const start = source.indexOf('  const TRAY = {');
  const end = source.indexOf('  function restoreAll()', start);
  const element = (extra = {}) => {
    const style = new Map(), attrs = new Map();
    return {isConnected:true, style:{setProperty:(k, v) => style.set(k, v), removeProperty:k => style.delete(k),
      getPropertyValue:k => style.get(k) || '', getPropertyPriority:() => ''}, shown:() => style.get('display') !== 'none',
      setAttribute:(k, v) => attrs.set(k, v), removeAttribute:k => attrs.delete(k), hasAttribute:k => attrs.has(k),
      closest:() => null, contains:() => false, ...extra};
  };
  const menu = element({__reactFiber$x:{memoizedProps:{tooltip:'Quick Access Menu'}, return:null}});
  const holder = (description, d) => {
    const node = element({parentElement:menu});
    if (description) node.__reactFiber$x = {memoizedProps:{description}, return:null};
    node.svg = {parentElement:node, querySelectorAll:() => [{getAttribute:() => d}]};
    return node;
  };
  const battery = holder('Power Settings', 'M-2 20C7 22'), wifi = holder('Internet Settings', 'M3 33H10.54'),
    volume = holder('', 'M14.16 6L5.11 13.4H1V23.27'), other = holder('', 'M1 1'),
    bell = holder('View Notifications', 'M9 2a5 5 0 0 1 5 5');
  const time = element({parentElement:menu});
  const text = {nodeType:3, textContent:'11:02 PM', parentElement:time};
  time.childNodes = [text];
  let svgs = [battery.svg, wifi.svg, volume.svg, other.svg, bell.svg];
  menu.querySelectorAll = selector => selector === 'svg' ? svgs : selector === 'div,span' ? [time] : [];
  const document = {querySelectorAll:() => [menu], createTreeWalker:() => { let i = 0; return {nextNode:() => [text][i++] || null}; }};
  const hidden = new Map(), calls = [];
  const hideTarget = node => { hidden.set(node, {value:'', priority:''}); node.style.setProperty('display', 'none');
    node.setAttribute('data-framework-hidden', '1'); };
  const api = new Function('document', 'call', 'hidden', 'schedule', 'setTimeout', 'lastError', 'hideTarget', 'mountedMenu', 'NodeFilter',
    source.slice(start, end) + '\nreturn {systemIcons, hideTray, reportTray, set(hide, items) { trayHide = hide; trayItems = items; }};')(
      document, (...args) => calls.push(args), hidden, () => {}, fn => fn(), '', hideTarget, {isConnected:true}, {SHOW_TEXT:4});
  assert.deepEqual(Object.keys(api.systemIcons()).sort(), ['audio', 'battery', 'clock', 'notifications', 'wifi']);
  api.reportTray({});
  assert.deepEqual(calls.at(-1)[1].clock, {hour24:false}, "Steam's 12-hour clock is reported for the bar's clock");
  const all = {clock:true, battery:true, wifi:true, audio:true, notifications:true};
  api.set(true, {...all, audio:false});
  api.hideTray({});
  assert.deepEqual([time.shown(), battery.shown(), wifi.shown(), volume.shown(), other.shown(), bell.shown()],
    [false, false, false, true, true, false]);
  assert.equal(menu.shown(), true, 'the Quick Access button stays while it still shows something');
  api.set(true, all);
  api.hideTray({});
  assert.equal(menu.shown(), true, 'an icon FrameWork does not carry keeps it');
  assert.deepEqual(calls.at(-1), ['tray_drift', {left:['icon M1 1'], inferred:[]}],
    'what keeps Quick Access showing is reported once, for the log');
  const reported = calls.length;
  api.hideTray({});
  assert.equal(calls.length, reported, 'the same leftover is not reported again');
  svgs = [battery.svg, wifi.svg, volume.svg, bell.svg];
  api.hideTray({});
  assert.equal(menu.shown(), false, 'with everything in the Command Bar, the empty Quick Access area is hidden');
  api.set(true, {...all, clock:false});
  api.hideTray({});
  assert.deepEqual([menu.shown(), time.shown()], [true, true], "with the Clock off the bar, Steam's clock and its area return");
  api.set(true, {...all, notifications:false});
  api.hideTray({});
  assert.equal(bell.shown(), true, "with Notifications off the bar, Steam's own bell stays");
  api.set(false, all);
  api.hideTray({});
  assert.deepEqual([menu.shown(), time.shown(), battery.shown(), wifi.shown(), volume.shown()], [true, true, true, true, true],
    'nothing is hidden with the setting off');
});
