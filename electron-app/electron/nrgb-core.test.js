'use strict';

// Mock-backend tests for the Electron wiring: settings store and the
// profile/custom payload validation main.js applies before anything
// reaches the real backend. No hardware is touched.
// Run: node --test electron/nrgb-core.test.js

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('fs');
const os = require('os');
const path = require('path');
const {
  DEFAULT_SETTINGS,
  validateSettingsPatch,
  readSettings,
  writeSettings,
  buildBackendCommand,
  filterChannels,
  isSafeExternalUrl,
  ELECTRON_PERF,
} = require('./nrgb-core');

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'nrgb-test-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

test('settings default to all OFF on a fresh install', (t) => {
  const dir = tempDir(t);
  const result = readSettings(dir);
  assert.equal(result.ok, true);
  assert.deepEqual(result.settings, {
    startup: false,
    restore: false,
    sleep: false,
    lowcpu: false,
  });
  assert.deepEqual(DEFAULT_SETTINGS, result.settings);
});

test('settings round-trip through the atomic write', (t) => {
  const dir = tempDir(t);
  const written = writeSettings(dir, {
    startup: true,
    restore: false,
    sleep: true,
    lowcpu: false,
  });
  assert.equal(written.startup, true);
  const result = readSettings(dir);
  assert.equal(result.ok, true);
  assert.deepEqual(result.settings, written);
  // No temp file left behind.
  assert.deepEqual(fs.readdirSync(dir), ['nrgb-settings.json']);
});

test('corrupt settings file is an honest error with defaults', (t) => {
  const dir = tempDir(t);
  fs.writeFileSync(path.join(dir, 'nrgb-settings.json'), '{not json', 'utf8');
  const result = readSettings(dir);
  assert.equal(result.ok, false);
  assert.match(result.error, /corrupt/);
  assert.deepEqual(result.settings, { ...DEFAULT_SETTINGS });
});

test('settings patch validation rejects non-booleans and unknown keys', () => {
  assert.deepEqual(validateSettingsPatch({ sleep: true }), {
    ok: true,
    patch: { sleep: true },
  });
  assert.equal(validateSettingsPatch({ sleep: 'yes' }).ok, false);
  assert.equal(validateSettingsPatch({ sleep: 1 }).ok, false);
  assert.equal(validateSettingsPatch({ theme: true }).ok, false);
  assert.equal(validateSettingsPatch({}).ok, false);
  assert.equal(validateSettingsPatch(null).ok, false);
  assert.equal(validateSettingsPatch('sleep').ok, false);
});

// A fake backend that records commands and answers like the real one,
// so the full profile/custom flow runs without hardware.
function mockBackend() {
  const profiles = new Map();
  const received = [];
  return {
    received,
    send(command) {
      received.push(command);
      switch (command.cmd) {
        case 'profile-save':
          profiles.set(command.name, { ...command });
          return { ok: true, error: null };
        case 'profile-list':
          return { ok: true, profiles: [...profiles.keys()], error: null };
        case 'profile-load': {
          const profile = profiles.get(command.name);
          return profile
            ? { ok: true, profile, error: null }
            : { ok: false, error: 'Profile not found' };
        }
        case 'profile-apply': {
          const profile = profiles.get(command.name);
          if (!profile) return { ok: false, error: 'Profile not found' };
          return {
            ok: true,
            appliedChannels: profile.channels,
            skippedChannels: [],
            profile,
            error: null,
          };
        }
        case 'profile-delete':
          return profiles.delete(command.name)
            ? { ok: true, error: null }
            : { ok: false, error: 'Profile not found' };
        case 'custom-apply':
          return {
            ok: true,
            appliedChannels: command.channels.slice(0, 1),
            skippedChannels: command.channels.slice(1),
            error: null,
          };
        default:
          return { ok: false, error: `Unknown command: ${command.cmd}` };
      }
    },
  };
}

test('profile flow: save "last", list, load, apply, delete', () => {
  const backend = mockBackend();
  const save = buildBackendCommand('profile-save', {
    name: 'last',
    channels: ['argb1', 'argb2'],
    effect: 'rainbow',
    color: '#8b5cf6',
    brightness: 80,
    speed: 55,
  });
  assert.equal(save.ok, true);
  assert.equal(save.command.color, '#8B5CF6');
  assert.equal(backend.send(save.command).ok, true);

  const list = buildBackendCommand('profile-list', undefined);
  assert.deepEqual(backend.send(list.command).profiles, ['last']);

  const load = buildBackendCommand('profile-load', { name: 'last' });
  const loaded = backend.send(load.command);
  assert.equal(loaded.ok, true);
  assert.equal(loaded.profile.effect, 'rainbow');

  const apply = buildBackendCommand('profile-apply', { name: 'last' });
  const applied = backend.send(apply.command);
  assert.deepEqual(applied.appliedChannels, ['argb1', 'argb2']);
  assert.deepEqual(applied.skippedChannels, []);

  const del = buildBackendCommand('profile-delete', { name: 'last' });
  assert.equal(backend.send(del.command).ok, true);
  assert.equal(backend.send(load.command).ok, false);
});

test('profile-save accepts the nested profile shape', () => {
  const built = buildBackendCommand('profile-save', {
    name: 'gaming',
    profile: { channels: ['onboard'], colors: ['#ff0000', '#00ff00'], brightness: 50 },
  });
  assert.equal(built.ok, true);
  assert.deepEqual(built.command.colors, ['#FF0000', '#00FF00']);
});

test('custom-apply validates 2-8 hex colours and brightness', () => {
  const backend = mockBackend();
  const good = buildBackendCommand('custom-apply', {
    channels: ['argb1', 'argb2'],
    colors: ['#ff0000', '#00ff00', '#0000ff'],
    brightness: 70,
  });
  assert.equal(good.ok, true);
  const result = backend.send(good.command);
  assert.deepEqual(result.appliedChannels, ['argb1']);
  assert.deepEqual(result.skippedChannels, ['argb2']);

  const badPayloads = [
    { channels: ['argb1'], colors: ['#ff0000'], brightness: 70 }, // too few
    {
      channels: ['argb1'],
      colors: Array.from({ length: 9 }, () => '#ff0000'),
      brightness: 70,
    }, // too many
    { channels: ['argb1'], colors: ['red', '#00ff00'], brightness: 70 }, // not hex
    { channels: ['argb1'], colors: ['#fff', '#00ff00'], brightness: 70 }, // short hex
    { channels: [], colors: ['#ff0000', '#00ff00'], brightness: 70 }, // no channels
    { channels: ['argb1'], colors: ['#ff0000', '#00ff00'], brightness: 'high' },
    { channels: ['../etc'], colors: ['#ff0000', '#00ff00'], brightness: 70 },
  ];
  for (const payload of badPayloads) {
    assert.equal(buildBackendCommand('custom-apply', payload).ok, false, JSON.stringify(payload));
  }
});

test('profile name validation blocks path tricks', () => {
  for (const name of ['', '  ', '../last', 'a/b', 'a\\b', '.hidden', 'x'.repeat(65), 42, null]) {
    assert.equal(
      buildBackendCommand('profile-load', { name }).ok,
      false,
      JSON.stringify(name),
    );
  }
  assert.equal(buildBackendCommand('profile-load', { name: 'last' }).ok, true);
  assert.equal(buildBackendCommand('profile-load', { name: 'My Profile 1' }).ok, true);
});

test('profile-save rejects bad channels, colour and brightness', () => {
  const base = { name: 'last', channels: ['argb1'], effect: 'static', color: '#ffffff', brightness: 10 };
  assert.equal(buildBackendCommand('profile-save', base).ok, true);
  assert.equal(buildBackendCommand('profile-save', { ...base, channels: [] }).ok, false);
  assert.equal(buildBackendCommand('profile-save', { ...base, color: 'white' }).ok, false);
  assert.equal(buildBackendCommand('profile-save', { ...base, brightness: NaN }).ok, false);
  assert.equal(
    buildBackendCommand('profile-save', { name: 'last', channels: ['argb1'], brightness: 10 }).ok,
    false,
  );
});

test('protocol 1.1 read-only/release/stream-stop ops are payload-free', () => {
  for (const kind of [
    'stream-stop',
    'getCapabilities',
    'getDevices',
    'getEffects',
    'getStatus',
    'getConflicts',
    'releaseOwnership',
  ]) {
    // Even a hostile payload cannot ride along: only { cmd } is built.
    assert.deepEqual(buildBackendCommand(kind, { channels: ['argb1'], color: '#ff0000' }), {
      ok: true,
      command: { cmd: kind },
    });
    assert.deepEqual(buildBackendCommand(kind), { ok: true, command: { cmd: kind } });
  }
  assert.equal(buildBackendCommand('shutdown').ok, false);
  assert.equal(buildBackendCommand('getEverything').ok, false);
});

test('filterChannels keeps only requested channels (skippedChannels path)', () => {
  assert.deepEqual(filterChannels(['argb1', 'evil', 'argb2'], ['argb1', 'argb2']), [
    'argb1',
    'argb2',
  ]);
  // Duplicate confirmations collapse to one (0.14.2 confirmation rule).
  assert.deepEqual(filterChannels(['argb1', 'argb1', 'argb2'], ['argb1', 'argb2']), [
    'argb1',
    'argb2',
  ]);
  assert.deepEqual(filterChannels(undefined, ['argb1']), []);
  assert.deepEqual(filterChannels('argb1', ['argb1']), []);
});

test('only http(s) links may be opened externally', () => {
  assert.equal(isSafeExternalUrl('https://example.com/page'), true);
  assert.equal(isSafeExternalUrl('http://example.com'), true);
  for (const bad of [
    'file:///C:/Windows/System32/calc.exe',
    'app://-/index.html',
    'javascript:alert(1)',
    'ms-msdt:/id PCWDiagnostic',
    'not a url',
    '',
    null,
    42,
  ]) {
    assert.equal(isSafeExternalUrl(bad), false, JSON.stringify(bad));
  }
});

test('performance profile: no GPU process, throttled hidden renderer', () => {
  // The 227.7 MB footprint is Electron's; the profile that trims it
  // must not silently regress.
  assert.equal(ELECTRON_PERF.disableHardwareAcceleration, true);
  const names = ELECTRON_PERF.switches.map(([name]) => name);
  for (const required of [
    'disable-features',
    'enable-low-end-device-mode',
    'disable-extensions',
    'disable-component-update',
    'disable-background-networking',
    'disk-cache-size',
    'renderer-process-limit',
    'js-flags',
  ]) {
    assert.ok(names.includes(required), required);
  }
  assert.equal(ELECTRON_PERF.webPreferences.backgroundThrottling, true);
  assert.equal(ELECTRON_PERF.webPreferences.spellcheck, false);
  assert.ok(ELECTRON_PERF.hiddenFrameRate < ELECTRON_PERF.visibleFrameRate);
});

test('custom-apply/profile-save carry effect, saturation, illumination', () => {
  const custom = buildBackendCommand('custom-apply', {
    channels: ['argb1'],
    effect: 'custom-rainbow',
    colors: ['#a020f0', '#00e5ff'],
    brightness: 90,
    speed: 40,
    saturation: 80,
    illumination: 60,
  });
  assert.equal(custom.ok, true);
  assert.equal(custom.command.effect, 'custom-rainbow');
  assert.equal(custom.command.saturation, 80);
  assert.equal(custom.command.illumination, 60);
  // A non-gradient effect must not ride the custom path.
  assert.equal(
    buildBackendCommand('custom-apply', {
      channels: ['argb1'],
      effect: 'rainbow',
      colors: ['#a020f0', '#00e5ff'],
      brightness: 90,
    }).ok,
    false,
  );
  const profile = buildBackendCommand('profile-save', {
    name: 'last',
    channels: ['argb1'],
    effect: 'multi-colour',
    colors: ['#ff0000', '#00e65c'],
    brightness: 100,
    speed: 50,
    saturation: 70,
    illumination: 30,
  });
  assert.equal(profile.ok, true);
  assert.equal(profile.command.saturation, 70);
  assert.equal(profile.command.illumination, 30);
  assert.equal(
    buildBackendCommand('profile-save', {
      name: 'last',
      channels: ['argb1'],
      effect: 'static',
      color: '#ffffff',
      brightness: 10,
      saturation: 'high',
    }).ok,
    false,
  );
});
