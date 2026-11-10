import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';

const source = readFileSync(new URL('../modules/dock_folders/bar.js', import.meta.url), 'utf8');
function slice(from, to) {
  const start = source.indexOf(from); const end = source.indexOf(to, start);
  assert.ok(start >= 0 && end > start, from); return source.slice(start, end);
}
const code = slice('  function restoreAll() {', '  function scan() {') +
  slice('  function canHide() {', '  function activate(key) {');

class Style { constructor() { this.props = new Map(); }
  getPropertyValue(n) { return this.props.get(n)?.[0] || ''; }
  getPropertyPriority(n) { return this.props.get(n)?.[1] || ''; }
  setProperty(n, v, p = '') { this.props.set(n, [v, p]); }
  removeProperty(n) { this.props.delete(n); } }
class El { constructor(tag) { this.nodeType = 1; this.tag = tag; this.children = []; this.style = new Style(); this.attrs = new Map(); this.isConnected = true; this.dataset = {}; }
  appendChild(c) { c.parentElement = this; this.children.push(c); return c; }
  remove() { const p = this.parentElement; p.children.splice(p.children.indexOf(this), 1); this.isConnected = false; }
  setAttribute(n, v) { this.attrs.set(n, v); } removeAttribute(n) { this.attrs.delete(n); }
  all() { return this.children.flatMap(c => [c, ...c.all()]); }
  querySelector(tag) { return this.all().find(c => c.tag === tag) || null; }
  contains(e) { return e === this || this.all().includes(e); } }

test('a running program window gets its icon in place of Steam\'s placeholder, and it is restorable', () => {
  const target = new El('div'); const holder = target.appendChild(new El('div')); const svg = holder.appendChild(new El('svg'));
  const window = 'overlay:gamescope.gamescope-0.window.168'; const prog = 'program:/c.desktop';
  const owned = new Set(); const hidden = new Map();
  const run = new Function('candidates', 'aliases', 'programIcons', 'programNames', 'hidden', 'addOwn', 'document',
    code + '\nreturn {showProgramIcons, restoreAll};')(
    new Map([[window, {key:window, label:'New Tab - Chromium', target}]]), {}, {[prog]: 'data:image/png;base64,AAAA'},
    [{key:prog, label:'Chromium'}], hidden, n => { owned.add(n); return n; }, {createElement: tag => new El(tag)});
  run.showProgramIcons();
  const img = holder.querySelector('img');
  assert.equal(img.src, 'data:image/png;base64,AAAA');
  assert.equal(svg.style.getPropertyValue('display'), 'none');
  // A second render without a rescan must not record "none" as the original style.
  img.remove(); run.showProgramIcons();
  run.restoreAll(); for (const n of owned) if (n.isConnected) n.remove();
  assert.equal(svg.style.getPropertyValue('display'), '');
  assert.equal(holder.querySelector('img'), null);
});

test('a grouped program window is hidden in the same mutation callback that adds it', () => {
  const prog = 'program:/c.desktop';
  const strip = new El('div'); strip.closest = () => null;
  const tab = new El('div'); tab.matches = () => false; tab.closest = () => null;
  tab.querySelectorAll = () => []; tab.title = 'New Tab - Chromium';
  strip.appendChild(tab);
  const other = new El('div'); Object.assign(other, {matches: () => false, closest: () => null,
    querySelectorAll: () => [], title: 'Other - Thing'});
  strip.appendChild(other);
  const menu = new El('div');
  const hidden = new Map(); const candidates = new Map();
  const env = {stopped:false, appStrip:strip, mountedMenu:menu, hidden, candidates, aliases:{},
    current:{enabled:true, hide_grouped_icons:true, root_members:[{key:prog,label:'Chromium'}], folders:[]},
    programNames:[{key:prog,label:'Chromium'}], programIcons:{},
    candidateNode: start => start, addOwn: n => n, document: {},
    describe: node => ({key:'overlay:gamescope.gamescope-0.window.' + node.title.length, label:node.title, icon:''})};
  const names = Object.keys(env);
  const {quickHide} = new Function(...names, code + '\nreturn {quickHide};')(...names.map(n => env[n]));
  quickHide([{addedNodes:[tab, other]}]);
  assert.equal(tab.style.getPropertyValue('display'), 'none');
  assert.equal(other.style.getPropertyValue('display'), '');
  assert.ok(candidates.has('overlay:gamescope.gamescope-0.window.18'));
  // Consolidation off: nothing is hidden.
  hidden.clear(); tab.style.removeProperty('display'); env.current.hide_grouped_icons = false;
  const second = new Function(...names, code + '\nreturn {quickHide};')(...names.map(n => env[n]));
  second.quickHide([{addedNodes:[tab]}]);
  assert.equal(tab.style.getPropertyValue('display'), '');
});

test('a reused Steam tray button is hidden again after Steam resets its style', () => {
  const target = new El('div'); target.closest = () => null;
  const hidden = new Map();
  const hideTarget = new Function('hidden', 'mountedMenu', code + '\nreturn hideTarget;')(
    hidden, new El('div'));
  assert.equal(hideTarget(target), true);
  assert.equal(target.style.getPropertyValue('display'), 'none');
  target.style.removeProperty('display');
  assert.equal(hideTarget(target), true);
  assert.equal(target.style.getPropertyValue('display'), 'none');
  assert.equal(hidden.size, 1);
});
