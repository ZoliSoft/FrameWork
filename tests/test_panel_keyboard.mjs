import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import vm from 'node:vm';

const html = readFileSync(new URL('../native/panel.html', import.meta.url), 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)?.[1];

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
  const window = {};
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
  vm.runInNewContext(script, {window,document,console:{log:message => messages.push(message)},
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
  const window = {};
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
  vm.runInNewContext(script, {window,document,console:{log() {}},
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
  const window = {};
  vm.runInNewContext(script, {window,document,console:{log() {}},
    Event:class { constructor(type) { this.type = type; } }});
  listeners.get('pointerdown')({target:field});
  window.fwKeyboard.text('ames');
  assert.equal(field.value, 'ames');
  window.fwKeyboard.text('');
  assert.equal(field.value, '');
  window.fwKeyboard.text('B');
  assert.equal(field.value, 'B');
});
