import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import vm from 'node:vm';

const source = readFileSync(new URL('../modules/customization/system_theme.js', import.meta.url), 'utf8');

class Style {
  constructor(decls) {
    this.props = new Map(Object.entries(decls).map(([name, value]) => {
      const important = value.endsWith(' !important');
      return [name, {value:important ? value.slice(0, -11) : value, priority:important ? 'important' : ''}];
    }));
  }
  get length() { return this.props.size; }
  item(i) { return [...this.props.keys()][i]; }
  getPropertyValue(name) { return this.props.get(name)?.value || ''; }
  getPropertyPriority(name) { return this.props.get(name)?.priority || ''; }
  setProperty(name, value, priority = '') { this.props.set(name, {value, priority}); }
}
function sheet(rules, owner = {}) {
  const cssRules = rules.map(decls => {
    const style = new Style(decls);
    return new Proxy({style}, {});
  });
  return {cssRules, ownerNode:{dataset:{}, closest:() => null, ...owner}};
}
function page(sheets) {
  const window = {};
  const context = vm.createContext({
    window, performance:{now:() => 0}, setTimeout:fn => fn(),
    MutationObserver:class { observe() {} disconnect() {} },
    document:{styleSheets:sheets, head:{}, documentElement:{}},
  });
  // Indexed access (style[i]) as CSSStyleDeclaration provides.
  for (const s of sheets) for (const rule of s.cssRules)
    rule.style = new Proxy(rule.style, {get:(target, key) =>
      typeof key === 'string' && /^\d+$/.test(key) ? target.item(Number(key)) :
      typeof target[key] === 'function' ? target[key].bind(target) : target[key]});
  const run = config => vm.runInContext('(' + source + ')(' + JSON.stringify(config) + ')', context);
  return {run, window};
}
const value = (s, rule, prop) => s.cssRules[rule].style.getPropertyValue(prop);
const hue = rgb => {
  const [r, g, b] = rgb.match(/[\d.]+/g).slice(0, 3).map(n => n / 255);
  const max = Math.max(r, g, b), min = Math.min(r, g, b), d = max - min;
  if (!d) return 0;
  const h = max === r ? ((g - b) / d) % 6 : max === g ? (b - r) / d + 2 : (r - g) / d + 4;
  return Math.round((h * 60 + 360) % 360);
};
const EMBER = {hash:'ember', accent:[25, 1, 0.72], surface:[355, 0.18, 0.12]};

test('Steam blues and blue-greys follow the theme; everything else is left alone', () => {
  const steam = sheet([
    {'background-color':'rgb(26, 159, 255)', color:'rgb(255, 255, 255)'},          // focus blue, white text
    {'background-color':'rgb(35, 38, 46)', 'border-top-color':'#3d4450'},           // surfaces
    {color:'rgb(171, 171, 171)', 'background-color':'rgb(110, 20, 20)'},            // grey text, tag color
    {color:'rgb(89, 191, 64)', 'outline-color':'rgb(222, 54, 24)'},                 // status colors
    {'background-image':'linear-gradient(rgb(0, 153, 209), rgba(0, 101, 188, 0.75))'},
    {'box-shadow':'0 0 4px rgba(0, 140, 255, 0.39) !important'},
    {'--color-accent-8':'#1a9fff', 'width':'10px'},
    {'background-color':'rgb(20, 78, 110)'},                                         // tag palette (blue)
  ]);
  const own = sheet([{color:'#30b9ff'}], {dataset:{framework:'1'}});
  const {run, window} = page([steam, own]);
  const result = run(EMBER);
  assert.equal(result.applied, true);

  assert.equal(hue(value(steam, 0, 'background-color')), 25, 'Steam blue takes the accent hue');
  assert.equal(value(steam, 0, 'color'), 'rgb(255, 255, 255)', 'white text untouched');
  assert.equal(hue(value(steam, 1, 'background-color')), 355, 'surfaces take the background hue');
  assert.equal(hue(value(steam, 1, 'border-top-color')), 355);
  assert.equal(value(steam, 2, 'color'), 'rgb(171, 171, 171)');
  assert.equal(value(steam, 2, 'background-color'), 'rgb(110, 20, 20)');
  assert.equal(value(steam, 3, 'color'), 'rgb(89, 191, 64)', 'status green untouched');
  assert.equal(value(steam, 3, 'outline-color'), 'rgb(222, 54, 24)');
  assert.match(value(steam, 4, 'background-image'), /^linear-gradient\(rgb\(\d+, \d+, \d+\), rgba\(\d+, \d+, \d+, 0\.75\)\)$/);
  assert.ok(!value(steam, 4, 'background-image').includes('0, 153, 209'), 'every gradient stop is remapped');
  assert.equal(steam.cssRules[5].style.getPropertyPriority('box-shadow'), 'important', '!important survives');
  assert.match(value(steam, 5, 'box-shadow'), /^0 0 4px rgba\(\d+, \d+, \d+, 0\.39\)$/);
  assert.equal(hue(value(steam, 6, '--color-accent-8')), 25, "Steam's own color variables are themed");
  assert.equal(value(steam, 6, 'width'), '10px');
  assert.equal(value(steam, 7, 'background-color'), 'rgb(20, 78, 110)', 'collection tag colors keep their meaning');
  assert.equal(value(own, 0, 'color'), '#30b9ff', "FrameWork's own styles are skipped");

  // Lightness is kept, so contrast is too.
  const lightness = rgb => { const v = rgb.match(/[\d.]+/g).slice(0, 3).map(Number); return (Math.max(...v) + Math.min(...v)) / 510; };
  assert.ok(Math.abs(lightness(value(steam, 1, 'background-color')) - lightness('rgb(35, 38, 46)')) < 0.01);

  assert.deepEqual({...run(EMBER)}, {applied:true, unchanged:true, edits:6},
    'the same theme again is a no-op');
  run({hash:'mint', accent:[158, 0.63, 0.69], surface:[189, 0.5, 0.13]});
  assert.equal(hue(value(steam, 0, 'background-color')), 158, 're-theming starts from Steam\'s colors, not Ember\'s');
  assert.equal(hue(value(steam, 1, 'background-color')), 189);

  const restored = run(null);
  assert.equal(restored.applied, false);
  assert.equal(value(steam, 0, 'background-color'), 'rgb(26, 159, 255)');
  assert.equal(value(steam, 1, 'border-top-color'), '#3d4450');
  assert.equal(value(steam, 4, 'background-image'), 'linear-gradient(rgb(0, 153, 209), rgba(0, 101, 188, 0.75))');
  assert.equal(value(steam, 5, 'box-shadow'), '0 0 4px rgba(0, 140, 255, 0.39)');
  assert.equal(steam.cssRules[5].style.getPropertyPriority('box-shadow'), 'important');
  assert.equal(value(steam, 6, '--color-accent-8'), '#1a9fff');
  assert.deepEqual({...run(null)}, {applied:false, restored:0}, 'restoring twice is harmless');
});

test('visible pages are themed in slices; hidden popups in one pass', () => {
  const rules = Array.from({length:50}, () => ({'background-color':'rgb(26, 159, 255)'}));
  for (const hidden of [false, true]) {
    const steam = sheet(rules.map(r => ({...r})));
    const timers = []; let clock = 0;
    const window = {};
    const context = vm.createContext({window, performance:{now:() => (clock += 5)},
      setTimeout:fn => timers.push(fn), MutationObserver:class { observe() {} disconnect() {} },
      document:{hidden, styleSheets:[steam], head:{}, documentElement:{}}});
    for (const rule of steam.cssRules) rule.style = new Proxy(rule.style, {get:(target, key) =>
      typeof key === 'string' && /^\d+$/.test(key) ? target.item(Number(key)) :
      typeof target[key] === 'function' ? target[key].bind(target) : target[key]});
    vm.runInContext('(' + source + ')(' + JSON.stringify(EMBER) + ')', context);
    const done = steam.cssRules.filter(rule => rule.style.getPropertyValue('background-color') !== 'rgb(26, 159, 255)').length;
    if (hidden) assert.equal(done, 50, 'hidden pages finish at once');
    else {
      assert.ok(done < 50 && timers.length === 1, 'visible pages yield between slices');
      while (timers.length) timers.shift()();
      assert.equal(steam.cssRules.filter(rule => rule.style.getPropertyValue('background-color') === 'rgb(26, 159, 255)').length, 0);
    }
  }
});

test('neutral greys in a theme give a grey Steam rather than a tinted one', () => {
  const steam = sheet([{'background-color':'rgb(35, 38, 46)'}]);
  const {run} = page([steam]);
  run({hash:'grey', accent:[50, 1, 0.66], surface:[0, 0, 0.1]});
  const [r, g, b] = value(steam, 0, 'background-color').match(/\d+/g).map(Number);
  assert.ok(r === g && g === b, 'a grey background theme removes the blue cast');
});

test("neutral surfaces get FrameWork's stylesheet: handles light up, tiles keep Steam's backgrounds", () => {
  const nodes = new Map(), appended = [];
  const element = tag => {
    const el = {tag, dataset:{}, attrs:{}, children:[], textContent:'', id:'',
      setAttribute(k, v) { this.attrs[k] = v; if (k === 'id') { this.id = v; nodes.set(v, this); } },
      appendChild(child) { this.children.push(child); if (child.id) nodes.set(child.id, child); appended.push(child); return child; },
      append(...kids) { kids.forEach(k => this.appendChild(k)); },
      remove() { nodes.delete(this.id); }};
    return el;
  };
  const document = {styleSheets:[], title:'SteamVR - systemui', head:element('head'), body:element('body'), documentElement:element('html'),
    getElementById:id => nodes.get(id) || null, createElement:tag => element(tag), createElementNS:(ns, tag) => element(tag),
    querySelectorAll:() => []};
  const style = document.createElement('style');
  Object.defineProperty(style, 'id', {set(v) { this._id = v; nodes.set(v, this); }, get() { return this._id; }});
  document.createElement = () => style;
  const context = vm.createContext({window:{}, performance:{now:() => 0}, setTimeout:fn => fn(),
    MutationObserver:class { observe() {} disconnect() {} }, document});
  const colors = {accent:'#ffb454', blue:'#ff8c32', surface:'#151515', 'surface-raised':'#252321',
    'control-hover':'#65472a', selected:'#67431c', inactive:'#9a8f84'};
  vm.runInContext('(' + source + ')(' + JSON.stringify({...EMBER, hash:'hev', colors}) + ')', context);
  const css = nodes.get('framework-system-theme-style').textContent;
  assert.match(css, /grabhandle_GrabHandleButton"\]:hover \[class\*="grabhandle_GrabHandleBar"\][^{]*\{background-color:var\(--fws-accent\)/,
    "SteamVR's move handle takes the accent when pointed at");
  assert.match(css, /frameresizehandle_ResizeHandleButton"\]:hover/);
  assert.match(css, /--fws-accent:#ffb454/);
  assert.doesNotMatch(css, /menu-tile"\][^{ ]*\{background/, "the side menu's tiles keep Steam's backgrounds");
  assert.ok(nodes.get('framework-system-theme-defs'), 'the icon gradient is defined in the page');
  vm.runInContext('(' + source + ')(null)', context);
  assert.ok(!nodes.get('framework-system-theme-style') && !nodes.get('framework-system-theme-defs'), 'restoring removes both');
});
