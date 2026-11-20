import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import vm from 'node:vm';

const html = readFileSync(new URL('../native/panel.html', import.meta.url), 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)?.[1];

test('secondary bracer requests stay scoped and resize reports use its own viewport',()=>{
  const styles=new Map(),messages=[],frames=[],listeners=new Map();
  const document={body:{classList:{toggle(){}}},documentElement:{style:{setProperty:(k,v)=>styles.set(k,v)}},addEventListener(){}};
  const window={location:{search:'?view=wrist&bracer=secondary'},dispatchEvent(){},addEventListener:(name,callback)=>listeners.set(name,callback)};
  const context={window,document,URLSearchParams,console:{log:message=>messages.push(message)},
    requestAnimationFrame:fn=>frames.push(fn),innerWidth:688,innerHeight:500,Event:class{constructor(type){this.type=type;}}};
  vm.runInNewContext(script,context);
  window.frameworkPanel.setState({panelFraction:.45,stripFraction:.5,wrist:{panelWidth:.24},wristSecondary:{panelWidth:.22}});
  assert.equal(styles.get('--fw-panel-frac'),'1');assert.equal(styles.get('--fw-strip-frac'),'1');
  window.frameworkPanel.wrist({panelWidth:.3});
  assert.equal(JSON.parse(messages.at(-1).slice(9)).bracer,'secondary');
  window.frameworkPanel.wrist({bracer:'primary',panelWidth:.4});
  assert.equal(JSON.parse(messages.at(-1).slice(9)).bracer,'primary');
  window.frameworkPanel.wristLayout(1);window.frameworkPanel.wristLayout(2);
  while(frames.length)frames.shift()();
  let report=JSON.parse(messages.at(-1).slice(9));assert.equal(report.action,'wristLayout');assert.equal(report.epoch,2);assert.equal(report.width,688);
  context.innerWidth=1024;context.innerHeight=768;listeners.get('resize')();while(frames.length)frames.shift()();
  report=JSON.parse(messages.at(-1).slice(9));assert.equal(report.width,1024);assert.equal(report.height,768);
});

test('SteamVR keyboard follows only the field that opened it across form renders', () => {
  assert.ok(script);
  const listeners = new Map();
  const messages = [];
  let fields = [];
  const document = {
    addEventListener(name, listener) { listeners.set(name, listener); },
    querySelectorAll() { return fields; },
    body:{classList:{toggle() {}}},
  };
  const window = {location:{search:''}};
  const field = (id, placeholder, value = '') => ({
    dataset:{fwKeyboardField:id}, placeholder, value, maxLength:42, isConnected:true,
    selectionStart:value.length, selectionEnd:value.length,
    events:[], dispatchEvent(event) { this.events.push(event.type); },
    setSelectionRange(start, end) { this.selectionStart = start; this.selectionEnd = end; },
    setRangeText(text, start, end) {
      this.value = this.value.slice(0, start) + text + this.value.slice(end);
      this.setSelectionRange(start + text.length, start + text.length);
    },
    closest() { return this; },
  });
  vm.runInNewContext(script, {window,document,URLSearchParams,console:{log:message => messages.push(message)},
    Event:class { constructor(type) { this.type = type; } }});

  const original = field('edit-folder:games', 'Folder name', 'Games');
  fields = [original];
  listeners.get('pointerdown')({target:original});
  assert.equal(JSON.parse(messages[0].slice('FW_PANEL:'.length)).text, 'Games');

  original.isConnected = false;
  const unrelated = field('add-folder', 'Folder name');
  const replacement = field('edit-folder:games', 'Folder name', 'Games');
  fields = [unrelated, replacement];
  assert.equal(window.fwKeyboard.text('Games!'), true);
  assert.equal(replacement.value, 'Games!');
  assert.deepEqual(replacement.events, ['input']);
  assert.equal(unrelated.value, '');

  replacement.isConnected = false;
  fields = [unrelated];
  assert.equal(window.fwKeyboard.text('Wrong field'), false);
  window.fwKeyboard.done();
  assert.equal(window.fwKeyboard.text('Late text'), false);
  assert.equal(unrelated.value, '');
});

test('buffered keyboard edits at the panel caret and replaces selected text', () => {
  const listeners = new Map();
  const document = {
    addEventListener(name, listener) { listeners.set(name, listener); },
    querySelectorAll() { return [field]; },
    body:{classList:{toggle() {}}},
  };
  const window = {location:{search:''}};
  const field = {
    dataset:{fwKeyboardField:'edit-folder:games'}, placeholder:'Folder name', value:'Games',
    maxLength:42, isConnected:true, selectionStart:0, selectionEnd:0,
    closest() { return this; },
    setSelectionRange(start, end) { this.selectionStart = start; this.selectionEnd = end; },
    setRangeText(text, start, end) {
      this.value = this.value.slice(0, start) + text + this.value.slice(end);
      this.setSelectionRange(start + text.length, start + text.length);
    },
    dispatchEvent() {},
  };
  vm.runInNewContext(script, {window,document,URLSearchParams,console:{log() {}},
    Event:class { constructor(type) { this.type = type; } }});
  listeners.get('pointerdown')({target:field});
  window.fwKeyboard.text('GamesA');
  assert.equal(field.value, 'AGames');
  assert.equal(field.selectionStart, 1);
  listeners.get('pointerdown')({target:field}); // Reopening the same field must keep the keyboard buffer.
  window.fwKeyboard.text('GamesAB');
  assert.equal(field.value, 'ABGames');
  field.setSelectionRange(0, field.value.length);
  window.fwKeyboard.text('GamesA');
  assert.equal(field.value, '');
  window.fwKeyboard.done();
});

test('Steam keyboard clearing and first-character deletion cannot leave stale panel text', () => {
  const listeners = new Map();
  const field = {
    dataset:{fwKeyboardField:'edit-folder:games'}, placeholder:'Folder name', value:'Games',
    maxLength:42, isConnected:true, selectionStart:0, selectionEnd:0,
    closest() { return this; },
    setSelectionRange(start, end) { this.selectionStart = start; this.selectionEnd = end; },
    setRangeText(text, start, end) {
      this.value = this.value.slice(0, start) + text + this.value.slice(end);
      this.setSelectionRange(start + text.length, start + text.length);
    },
    dispatchEvent() {},
  };
  const document = {addEventListener(name, listener) { listeners.set(name, listener); },
    querySelectorAll() { return [field]; }, body:{classList:{toggle() {}}}};
  const window = {location:{search:''}};
  vm.runInNewContext(script, {window,document,URLSearchParams,console:{log() {}},
    Event:class { constructor(type) { this.type = type; } }});
  listeners.get('pointerdown')({target:field});
  window.fwKeyboard.text('ames');
  assert.equal(field.value, 'ames');
  window.fwKeyboard.text('');
  assert.equal(field.value, '');
  window.fwKeyboard.text('B');
  assert.equal(field.value, 'B');
});
