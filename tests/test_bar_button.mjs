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
    'covered', 'hideTarget',
    'let stopped = false, mountedMenu = null;\n' + source.slice(renderStart, renderEnd) +
    '\nrender(); return mountedMenu;');
  const menu = {title:'FrameWork'};
  const result = testRender(root, {enabled:false,hide_grouped_icons:true},
    () => calls.push('restore'), () => calls.push('remove'), () => menu,
    () => {}, () => calls.push('programs'), new Map(), () => false,
    () => new Set(), () => false, () => {});
  assert.equal(result, menu);
  assert.deepEqual(mounted, [menu]);
  assert.deepEqual(calls, ['remove','restore']);
});

test('toggled-on puzzle piece and rim use the blue/purple gradient', () => {
  const css = source.slice(source.indexOf('const CSS = `'), source.indexOf('`;', source.indexOf('const CSS = `')));
  assert.match(css, /\[aria-pressed="true"\] \.fw-bar-piece\{fill:url\(#fw-puzzle-blue-purple\)/);
  assert.match(css, /\[aria-pressed="true"\] \.fw-bar-rim\{stroke:url\(#fw-puzzle-blue-purple\)/);
  assert.match(source, /setAttribute\('id', 'fw-puzzle-blue-purple'\)/);
  assert.match(source, /\['0%', '#30b9ff'\], \['100%', '#9d66ff'\]/);
});
