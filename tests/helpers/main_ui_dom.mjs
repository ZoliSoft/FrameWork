// The fake DOM and helpers shared by the panel script tests (tests/test_ui_*.mjs). Not a test
// itself: tools/run_tests.py runs only tests/*.mjs.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

export const source = readFileSync(new URL('../../modules/dock_folders/main_ui.js', import.meta.url), 'utf8');

export class Element {
  constructor(tag) {
    this.tag = tag; this.className = '';
    // One class list, as in a browser: className and classList are the same attribute.
    const names = () => this.className.split(/\s+/).filter(Boolean);
    this.classList = {add: name => { if (!names().includes(name)) this.className = [...names(), name].join(' '); },
      remove: name => { this.className = names().filter(other => other !== name).join(' '); },
      contains: name => names().includes(name),
      toggle: (name, on = !names().includes(name)) => { this.classList[on ? 'add' : 'remove'](name); return on; }};
    this.children = []; this.handlers = new Map(); this.attributes = new Map();
    this.dataset = {}; this.style = {setProperty(name, value) { this[name] = value; },
      removeProperty(name) { delete this[name]; }}; this.isConnected = true; this.ownText = '';
  }
  set textContent(value) { this.ownText = String(value); this.children = []; }
  get textContent() { return this.ownText + this.children.map(child => child.textContent).join(''); }
  appendChild(child) { child.detach?.(); child.parent = this; this.children.push(child); return child; }
  insertBefore(child, before) {
    if (!before) return this.appendChild(child);
    child.detach?.(); child.parent = this; this.children.splice(this.children.indexOf(before), 0, child); return child;
  }
  detach() { const at = this.parent?.children.indexOf(this) ?? -1; if (at >= 0) this.parent.children.splice(at, 1); this.parent = null; }
  replaceChildren(...children) { this.children = []; this.ownText = ''; children.forEach(child => this.appendChild(child)); }
  remove() { this.detach(); this.isConnected = false; }
  replaceWith(other) { const index = this.parent.children.indexOf(this); this.parent.children[index] = other; other.parent = this.parent; }
  get parentNode() { return this.parent || null; }
  contains(other) { for (let at = other; at; at = at.parent) if (at === this) return true; return false; }
  // No layout here: every element reports this box unless a test gives it its own.
  getBoundingClientRect() { return {top:90, bottom:82, left:0, right:400}; }
  click() { if (!this.disabled) this.fire('click'); }
  dispatchEvent(event) { this.handlers.get(event.type)?.(event); return true; }
  querySelectorAll(selector) { return descendants(this).slice(1).filter(child => child.matches(selector)); }
  get tagName() { return this.tag.toUpperCase(); }
  matches(selector) { return selector.split(',').includes(this.tag); }
  querySelector(selector) { return descendants(this).slice(1).find(child => child.matches(selector)) || null; }
  // Enough markup to tell two builds apart: what the UI sets on its elements.
  get outerHTML() {
    const style = Object.entries(this.style).filter(([, value]) => typeof value !== 'function');
    const own = JSON.stringify([this.className, this.title, this.disabled, this.type, [...this.attributes], this.dataset, style]);
    return `<${this.tag} ${own}>${this.ownText}${this.children.map(child => child.outerHTML).join('')}</${this.tag}>`;
  }
  setAttribute(name, value) { this.attributes.set(name, String(value)); }
  getAttribute(name) { return this.attributes.get(name) || ''; }
  addEventListener(name, handler) { this.handlers.set(name, handler); }
  fire(name, extra = {}) {
    this.handlers.get(name)?.({target:this,clientX:0,clientY:0,button:0,
      preventDefault() {},stopPropagation() {},...extra});
  }
  closest(selector) {
    let element = this;
    while (element) {
      if (selector === '[data-fw-key]' && element.dataset.fwKey) return element;
      if (selector === '[data-fw-location]' && element.dataset.fwLocation) return element;
      if (selector === '[data-fw-folder]' && element.dataset.fwFolder) return element;
      if (selector === '[data-fw-trash]' && element.dataset.fwTrash) return element;
      if (selector === '[data-fw-panel-module]' && element.dataset.fwPanelModule) return element;
      if (selector === '.fw-tile-edit' && element.className?.includes('fw-tile-edit')) return element;
      if (selector === '.fw-cuff-cell' && element.className?.includes('fw-cuff-cell')) return element;
      element = element.parent;
    }
    return null;
  }
}
export function descendants(root) { return [root, ...root.children.flatMap(descendants)]; }
export function find(root, predicate) { return descendants(root).find(predicate); }
export const flush = () => new Promise(setImmediate);
// Customization and Settings show one tab at a time: open the one named ('manage:bracers').
// Settings → General is one pane (once General and System): 'manage-general:streaming' and
// 'manage-system:about' open it; the PC app's Settings is that pane alone, with no tabs. Tweaks is
// one pane: 'tweaks:screenshots' needs no tab.
export function openTab(root, tab) {
  const [page] = tab.split(':');
  if (page === 'tweaks') return;
  if (page === 'manage-general' || page === 'manage-system' || tab === 'manage:system') {
    if (!find(root, el => el.dataset?.fwTab?.startsWith('manage:'))) return;  // the PC's single pane
    // The modules are switched under Panel → Buttons, and About has its own tab.
    if (tab === 'manage-system:modules') { openTab(root, 'manage:panel'); return openTab(root, 'panel:buttons'); }
    return openTab(root, tab === 'manage-system:about' ? 'manage:about' : 'manage:general');
  }
  // The headset's Settings keeps its systems under Systems: Settings → Systems → Bracers.
  const system = /^manage:(panel|bar|bracers|visor|screens)$/.exec(tab);
  if (system && find(root, el => el.dataset?.fwTab === 'manage:systems')) {
    openTab(root, 'manage:systems');
    return openTab(root, 'systems:' + system[1]);
  }
  const button = find(root, el => el.dataset?.fwTab === tab);
  assert.ok(button, 'there is a ' + tab + ' tab');
  if (button.attributes.get('aria-selected') !== 'true') button.fire('click');
}
