// Renderer logic tests: synced-state rules and the capability gate
// that keeps non-ASUS / detected-only hardware grey. No hardware.
// Run: npm test   (needs Node >= 22.18 for native TS type stripping)

import test from 'node:test';
import assert from 'node:assert/strict';
import {
  INITIAL_LIGHTING,
  SWATCHES,
  adjustColour,
  availableEffectIds,
  backendEffectName,
  buildHardwareView,
  buildPowerOffPayload,
  deselectRestoreChannels,
  effectControls,
  effectiveColour,
  effectiveGradientStops,
  lightingMatchesSnapshot,
  patchChangesAppliedLighting,
  peripheralCategoryLabel,
  powerOffChannels,
  resolvePowerOnAction,
  resolvePowerOnPayload,
} from './nrgb-data.ts';

test('colour/speed preferences do not desync effects that ignore them', () => {
  const rainbow = { ...INITIAL_LIGHTING, effect: 'rainbow' };
  // Colour is unused by Rainbow: stored preference, still synced.
  assert.equal(patchChangesAppliedLighting(rainbow, { color: '#ff0000' }), false);
  // Speed drives Rainbow: a change desyncs.
  assert.equal(patchChangesAppliedLighting(rainbow, { speed: 90 }), true);

  const staticFx = { ...INITIAL_LIGHTING, effect: 'static' };
  assert.equal(patchChangesAppliedLighting(staticFx, { color: '#ff0000' }), true);
  assert.equal(patchChangesAppliedLighting(staticFx, { speed: 90 }), false);

  const breathing = { ...INITIAL_LIGHTING, effect: 'breathing' };
  assert.equal(patchChangesAppliedLighting(breathing, { color: '#ff0000' }), true);
  assert.equal(patchChangesAppliedLighting(breathing, { speed: 90 }), true);
});

test('effect/brightness changes desync; no-op patches never do', () => {
  const current = { ...INITIAL_LIGHTING, effect: 'rainbow' };
  assert.equal(patchChangesAppliedLighting(current, { effect: 'static' }), true);
  assert.equal(patchChangesAppliedLighting(current, { brightness: 10 }), true);
  assert.equal(patchChangesAppliedLighting(current, { effect: 'rainbow' }), false);
  assert.equal(patchChangesAppliedLighting(current, { color: current.color }), false);
  assert.equal(patchChangesAppliedLighting(current, { brightness: current.brightness }), false);
  assert.equal(patchChangesAppliedLighting(current, {}), false);
});

function detectFixture(overrides = {}) {
  return {
    ok: true,
    version: '1.1.0',
    controllerPresent: true,
    probeOk: true,
    firmware: null,
    argbChannels: 1,
    controllableChannels: ['argb1'],
    headers: [
      {
        key: 'argb1',
        label: 'ARGB Header 1',
        configuredLeds: 60,
        maxLeds: 120,
        controllable: true,
        status: 'VERIFIED',
      },
    ],
    motherboard: {
      present: true,
      model: 'ASUS TUF GAMING B850M-E WIFI',
      status: 'VERIFIED',
      onboardLeds: 0,
      manufacturer: 'ASUSTeK',
      vendor: 'ASUS',
      rgb12vHeaders: 1,
      rgb12vStatus: 'DETECTED ONLY',
    },
    ram: [
      {
        locator: 'DIMM_A1',
        manufacturer: 'G.Skill',
        partNumber: 'F5-6000J3636F16G',
        capacityMb: 16384,
        brand: 'G.SKILL',
        status: 'DETECTED ONLY',
        rgbCapable: true,
      },
    ],
    peripherals: [],
    vendors: [
      { name: 'MSI', status: 'detected-only' },
      { name: 'Gigabyte', status: 'detected-only' },
      { name: 'ASRock', status: 'detected-only' },
      { name: 'Colorful', status: 'unknown' },
    ],
    ramBrands: [{ brand: 'G.SKILL', status: 'detected-only' }],
    conflict: { safeMode: false, vendorApp: null, message: null },
    statusMessage: null,
    effects: ['rainbow', 'static', 'breathing', 'spectrum-cycle', 'wave', 'comet', 'gradient', 'custom-rainbow', 'multi-colour'],
    boardProfiles: [
      {
        id: 'asus-prime-x570-p', manufacturer: 'ASUS', model: 'PRIME X570-P',
        controllerType: 'ASUS Aura Sync controller (expected)',
        argbHeaders: 1, rgb12vHeaders: 2, onboardZones: -1,
        protocol: 'USB HID preferred', status: 'COMPATIBLE',
        controllable: false, physicalTestVerified: false, note: 'NOT VERIFIED',
      },
    ],
    gpus: [
      {
        name: 'NVIDIA GeForce GTX 960', vendor: 'EVGA',
        model: 'GeForce GTX 960',
        hardwareId: 'PCI\\VEN_10DE&DEV_1401&SUBSYS_29643842',
        status: 'DETECTED ONLY', present: true, controllable: false,
        rgbVerified: false,
        note: 'Detected only. Most GTX 960 models have no addressable RGB lighting.',
      },
    ],
    adapters: [
      { id: 'asus-aura', vendor: 'ASUS', ecosystem: 'Aura Sync', status: 'VERIFIED', detection: true, controllable: true, protocol: 'USB HID', note: '' },
      { id: 'colorful-igame', vendor: 'Colorful', ecosystem: 'iGame Center', status: 'NOT VERIFIED', detection: false, controllable: false, protocol: 'unknown', note: '' },
    ],
    ...overrides,
  };
}

test('capability gate: ASUS headers controllable, RAM/vendors stay grey', () => {
  const view = buildHardwareView(detectFixture(), new Set(['argb1']), new Set(), true);
  const byId = Object.fromEntries(view.devices.map((d) => [d.id, d]));
  assert.equal(byId.argb.supported, true);
  assert.equal(byId.motherboard.supported, true); // toggles headers, no onboard LEDs
  assert.deepEqual(byId.motherboard.channels, ['argb1']);
  assert.equal(byId.ram.supported, false);
  assert.equal(byId.ram.statusLabel, 'DETECTED ONLY');
  assert.deepEqual(view.controllableChannels, ['argb1']);

  // Dynamic compatibility: no vendor/company catalogue rows, no
  // RAM-brand rows — only hardware actually detected on this system.
  assert.equal(view.compatRows.filter((row) => row.id.startsWith('vendor-')).length, 0);
  assert.equal(view.compatRows.filter((row) => row.id.startsWith('ram-brand-')).length, 0);
  assert.deepEqual(
    view.compatRows.map((row) => row.id),
    ['motherboard', 'gpu-0', 'header-argb1', 'rgb-12v', 'ram-DIMM_A1'],
  );
  // Compatibility badges are exactly the five canonical statuses.
  const canonical = ['VERIFIED', 'COMPATIBLE', 'DETECTED ONLY', 'UNSUPPORTED', 'NOT VERIFIED'];
  assert.ok(view.compatRows.every((row) => canonical.includes(row.badge)));
  const byRow = Object.fromEntries(view.compatRows.map((r) => [r.id, r]));
  assert.equal(byRow.motherboard.badge, 'VERIFIED');
  assert.equal(byRow['header-argb1'].badge, 'VERIFIED');
  assert.equal(byRow['ram-DIMM_A1'].badge, 'DETECTED ONLY');
  // "max 120" is not printed in details; the ceiling rides on the
  // zone for the (i) icon instead.
  assert.ok(view.compatRows.every((row) => !/max \d+/.test(row.detail)));
  assert.ok(view.zones.every((zone) => !/max \d+/.test(zone.detail)));
  assert.equal(view.zones.find((z) => z.id === 'argb1').maxLeds, 120);
  const rgb12v = view.compatRows.find((row) => row.id === 'rgb-12v');
  assert.equal(rgb12v.supported, false);
  assert.equal(rgb12v.badge, 'DETECTED ONLY');
});

test('capability gate: no controllableChannels means nothing is controllable', () => {
  const detect = detectFixture({
    controllableChannels: [],
    headers: [
      {
        key: 'argb1',
        label: 'ARGB Header 1',
        configuredLeds: 60,
        maxLeds: 120,
        controllable: false,
        status: 'DETECTED ONLY',
      },
    ],
    motherboard: {
      present: true,
      model: 'MSI MAG B850 TOMAHAWK',
      status: 'DETECTED ONLY',
      onboardLeds: 0,
      manufacturer: 'MSI',
      vendor: 'MSI',
      rgb12vHeaders: 0,
      rgb12vStatus: null,
    },
  });
  const view = buildHardwareView(detect, new Set(), new Set(), true);
  assert.deepEqual(view.controllableChannels, []);
  assert.ok(view.devices.every((device) => device.supported === false));
  assert.ok(view.zones.every((zone) => zone.controllable === false));
});

test('capability gate: safe mode disables control even with channels listed', () => {
  const detect = detectFixture({
    conflict: { safeMode: true, vendorApp: 'Armoury Crate', message: null },
  });
  const view = buildHardwareView(detect, new Set(), new Set(), true);
  assert.deepEqual(view.controllableChannels, []);
  assert.ok(view.devices.every((device) => device.supported === false));
});

test('power OFF targets selected/controllable channels, never a restore', () => {
  const controllable = ['argb1', 'argb2', 'argb3'];
  // Selected channels that are controllable; uncontrollable ones drop out.
  assert.deepEqual(powerOffChannels(['argb2', 'ram'], [], [], controllable), ['argb2']);
  // Channels lit by the last confirmed apply count even if deselected
  // or their "Synced" label was cleared by a settings change.
  assert.deepEqual(
    powerOffChannels(['argb1'], ['argb2'], ['argb2', 'argb3'], controllable),
    ['argb1', 'argb2', 'argb3'],
  );
  // Nothing selected and nothing ever applied: the firmware lighting
  // is still on, so OFF means every controllable channel.
  assert.deepEqual(powerOffChannels([], [], [], controllable), controllable);
  // No controllable channel: no target, the switch must not claim off.
  assert.deepEqual(powerOffChannels(['argb1'], ['argb1'], ['argb1'], []), []);
});

test('power OFF payload is a real off apply: effect off, black, brightness 0', () => {
  assert.deepEqual(buildPowerOffPayload(['argb1', 'argb2']), {
    channels: ['argb1', 'argb2'],
    effect: 'off',
    color: '#000000',
    brightness: 0,
    speed: 0,
    saturation: 100,
    illumination: 50,
  });
  // 'off' is a backend power effect, not a studio effect. Wave /
  // Custom Rainbow / Multi-colour are, when the backend offers them.
  assert.deepEqual(
    availableEffectIds([
      'off',
      'rainbow',
      'static',
      'breathing',
      'spectrum-cycle',
      'wave',
      'comet',
      'gradient',
      'custom-rainbow',
      'multi-colour',
    ]),
    ['rainbow', 'static', 'breathing', 'cycle', 'wave', 'comet', 'gradient', 'custom-rainbow', 'multi-colour'],
  );
  // Unavailable effects stay unavailable — never a guessed name.
  assert.equal(backendEffectName('wave', ['rainbow', 'static']), null);
  assert.equal(backendEffectName('rainbow', ['wave']), null);
  assert.equal(backendEffectName('multi-colour', ['multi-color']), 'multi-color');
});

test('power ON re-applies the last confirmed payload on controllable channels', () => {
  const lastApplied = {
    channels: ['argb1', 'argb2'],
    effect: 'rainbow',
    color: '#8b5cf6',
    brightness: 80,
    speed: 55,
    saturation: 100,
    illumination: 50,
  };
  const base = {
    lastApplied,
    lighting: { ...INITIAL_LIGHTING, enabled: false },
    backendEffects: ['off', 'rainbow', 'static', 'breathing', 'cycle'],
    selected: ['argb1'],
    controllableChannels: ['argb1', 'argb2'],
    settingsChangedWhileOff: false,
  };
  assert.deepEqual(resolvePowerOnPayload(base), lastApplied);
  // A channel that stopped being controllable is not re-applied.
  assert.deepEqual(
    resolvePowerOnPayload({ ...base, controllableChannels: ['argb2'] }).channels,
    ['argb2'],
  );
  // None of the confirmed channels controllable anymore: nothing to
  // re-apply, the switch just enables for a manual Apply.
  assert.equal(resolvePowerOnPayload({ ...base, controllableChannels: [] }), null);
});

test('power ON before any apply, or after settings changed while off, uses studio settings', () => {
  const lighting = {
    ...INITIAL_LIGHTING,
    enabled: false,
    effect: 'static',
    color: '#ff0000',
    brightness: 40,
    speed: 10,
  };
  const base = {
    lastApplied: null,
    lighting,
    backendEffects: ['off', 'rainbow', 'static', 'breathing', 'cycle'],
    selected: ['argb2'],
    controllableChannels: ['argb1', 'argb2'],
    settingsChangedWhileOff: false,
  };
  // OFF had turned the firmware lighting off; ON lights the selected
  // channels with the current settings (backend effect name mapped).
  assert.deepEqual(resolvePowerOnPayload(base), {
    channels: ['argb2'],
    effect: 'static',
    color: '#ff0000',
    brightness: 40,
    speed: 10,
    saturation: 100,
    illumination: 50,
  });
  // Settings changed while off win over the older confirmed payload,
  // but keep its channels.
  const changed = resolvePowerOnPayload({
    ...base,
    lastApplied: {
      channels: ['argb1'],
      effect: 'rainbow',
      color: '#8b5cf6',
      brightness: 80,
      speed: 55,
      saturation: 100,
      illumination: 50,
    },
    settingsChangedWhileOff: true,
  });
  assert.deepEqual(changed, {
    channels: ['argb1'],
    effect: 'static',
    color: '#ff0000',
    brightness: 40,
    speed: 10,
    saturation: 100,
    illumination: 50,
  });
  // Current effect not offered by the backend and no confirmed
  // payload: nothing honest to send.
  assert.equal(
    resolvePowerOnPayload({ ...base, backendEffects: ['off', 'rainbow'] }),
    null,
  );
});

test('swatches are the calibrated list, identical to the backend', () => {
  // Pinned exactly: frontend and backend renderer must agree.
  assert.deepEqual(SWATCHES, [
    { name: 'Red', value: '#ff0000' },
    { name: 'Orange', value: '#ff7a00' },
    { name: 'Yellow', value: '#ffd400' },
    { name: 'Green', value: '#00e65c' },
    { name: 'Cyan', value: '#00e5ff' },
    { name: 'Blue', value: '#0057ff' },
    { name: 'Purple', value: '#a020f0' },
    { name: 'Pink', value: '#ff4fa3' },
  ]);
  assert.equal(new Set(SWATCHES.map((s) => s.value)).size, SWATCHES.length);
  // Identity defaults: the old brightness-80 default froze Rainbow.
  assert.equal(INITIAL_LIGHTING.brightness, 100);
  assert.equal(INITIAL_LIGHTING.speed, 50);
  assert.equal(INITIAL_LIGHTING.saturation, 100);
  assert.equal(INITIAL_LIGHTING.illumination, 50);
  assert.equal(INITIAL_LIGHTING.color, '#a020f0');
});

test('saturation/illumination really transform the applied colour', () => {
  // Identity at saturation 100, illumination 50.
  assert.equal(adjustColour('#ff0000', 100, 50), '#ff0000');
  assert.equal(adjustColour('#0000ff', 100, 50), '#0000ff');
  // Saturation 0 is grey (r = g = b).
  const grey = adjustColour('#ff0000', 0, 50);
  assert.equal(grey.slice(1, 3), grey.slice(3, 5));
  assert.equal(grey.slice(3, 5), grey.slice(5, 7));
  // Piecewise illumination: 50 is the colour itself, below deepens
  // monotonically toward black, above lightens toward white.
  const lightnessSum = (hex) =>
    parseInt(hex.slice(1, 3), 16) +
    parseInt(hex.slice(3, 5), 16) +
    parseInt(hex.slice(5, 7), 16);
  const sums = [0, 25, 50, 75, 100].map((illum) =>
    lightnessSum(adjustColour('#a020f0', 100, illum)),
  );
  for (let i = 1; i < sums.length; i += 1) {
    assert.ok(sums[i] > sums[i - 1], `illumination monotonic at step ${i}`);
  }
  assert.equal(adjustColour('#a020f0', 100, 0), '#000000');
  assert.equal(adjustColour('#a020f0', 100, 100), '#ffffff');
  assert.equal(adjustColour('#a020f0', 100, 50), '#a020f0');
  // The studio helpers feed the apply payload, not just the preview.
  const lighting = {
    ...INITIAL_LIGHTING,
    color: '#ff0000',
    saturation: 0,
    illumination: 50,
    gradientStops: ['#ff0000', '#0000ff'],
  };
  assert.equal(effectiveColour(lighting), grey);
  assert.equal(effectiveGradientStops(lighting).length, 2);
  assert.ok(effectiveGradientStops(lighting).every((c) => c !== '#ff0000' && c !== '#0000ff'));
});

test('studio changes desync only when they change the lit output', () => {
  const custom = { ...INITIAL_LIGHTING, studioMode: 'custom' };
  assert.equal(patchChangesAppliedLighting(custom, { gradientStops: ['#ff0000', '#00ff00'] }), true);
  assert.equal(patchChangesAppliedLighting(custom, { saturation: 40 }), true);
  // Static custom gradient: speed drives nothing, no desync.
  assert.equal(patchChangesAppliedLighting(custom, { speed: 90 }), false);
  // The preset colour picker does not drive a custom gradient.
  assert.equal(patchChangesAppliedLighting(custom, { color: '#ff0000' }), false);
  const rainbow = { ...INITIAL_LIGHTING, effect: 'rainbow' };
  // Saturation/illumination reach the streamed renderer now.
  assert.equal(patchChangesAppliedLighting(rainbow, { saturation: 40 }), true);
  assert.equal(patchChangesAppliedLighting(rainbow, { illumination: 80 }), true);
  assert.equal(patchChangesAppliedLighting(rainbow, { studioMode: 'custom' }), true);
  const multi = { ...INITIAL_LIGHTING, effect: 'multi-colour' };
  assert.equal(patchChangesAppliedLighting(multi, { gradientStops: ['#ff0000', '#00ff00'] }), true);
  assert.equal(patchChangesAppliedLighting(multi, { speed: 90 }), true);
  assert.equal(patchChangesAppliedLighting(multi, { color: '#ff0000' }), false);
});

test('power ON restores a custom gradient without another Apply', () => {
  const lastApplied = {
    kind: 'custom',
    payload: {
      channels: ['argb1'],
      effect: 'custom',
      colors: ['#ff0000', '#0000ff'],
      brightness: 70,
      speed: 30,
      saturation: 100,
      illumination: 50,
    },
  };
  const base = {
    lastApplied,
    lighting: { ...INITIAL_LIGHTING, enabled: false },
    backendEffects: ['off', 'rainbow', 'static', 'breathing', 'cycle', 'custom'],
    selected: ['argb1'],
    controllableChannels: ['argb1'],
    settingsChangedWhileOff: false,
  };
  assert.deepEqual(resolvePowerOnAction(base), lastApplied);
  // Settings changed while off: the edited gradient wins.
  const edited = resolvePowerOnAction({
    ...base,
    settingsChangedWhileOff: true,
    lighting: {
      ...INITIAL_LIGHTING,
      enabled: false,
      studioMode: 'custom',
      gradientStops: ['#00ff00', '#ffff00'],
      brightness: 60,
      speed: 20,
    },
  });
  assert.equal(edited.kind, 'custom');
  assert.deepEqual(edited.payload.colors, ['#00ff00', '#ffff00']);
  assert.deepEqual(edited.payload.channels, ['argb1']);
  assert.equal(edited.payload.effect, 'custom');
  assert.equal(edited.payload.saturation, 100);
  assert.equal(edited.payload.illumination, 50);
});

test('dynamic compat: only present mouse/keyboard, honest status, no placeholders', () => {
  const detect = detectFixture({
    peripherals: [
      { name: 'Glorious Model O (wired)', category: 'mouse', present: true, status: 'detected-only' },
      { name: 'Bloody MS68', category: 'keyboard', present: true, status: 'unsupported' },
      { name: 'Razer DeathAdder', category: 'mouse', present: false, status: 'detected-only' },
    ],
  });
  const view = buildHardwareView(detect, new Set(['argb1']), new Set(), true);
  const titles = view.compatRows.map((row) => row.title);
  assert.ok(titles.includes('Glorious Model O (wired)'));
  assert.ok(titles.includes('Bloody MS68'));
  assert.ok(!titles.includes('Razer DeathAdder'), 'absent devices never appear');
  assert.ok(!titles.includes('MSI') && !titles.includes('Gigabyte'));
  const peripheralRows = view.compatRows.filter((r) => r.id.startsWith('peripheral-'));
  assert.ok(peripheralRows.every((r) => !r.supported));
  assert.equal(peripheralRows.find((r) => r.title.includes('Bloody')).badge, 'UNSUPPORTED');
  assert.equal(peripheralRows.find((r) => r.title.includes('Glorious')).badge, 'DETECTED ONLY');

  // Settings view: present mouse/keyboard only, no fake control.
  assert.equal(view.peripherals.length, 2);
  assert.deepEqual(view.peripherals.map((p) => p.category), ['mouse', 'keyboard']);
  assert.ok(view.peripherals.every((p) => !p.controllable));
  assert.equal(view.peripherals.find((p) => p.name.includes('Bloody')).statusLabel, 'UNSUPPORTED');
  assert.equal(view.peripherals.find((p) => p.name.includes('Glorious')).statusLabel, 'DETECTED ONLY');
  assert.ok(view.peripherals.every((p) => /DETECTED ONLY/.test(p.note)));

  // Nothing detected at all: no rows, no invented hardware.
  const empty = buildHardwareView(
    detectFixture({
      controllerPresent: false,
      probeOk: false,
      controllableChannels: [],
      headers: [],
      motherboard: {
        present: false, model: null, status: 'not-detected', onboardLeds: 0,
        manufacturer: null, vendor: null, rgb12vHeaders: 0, rgb12vStatus: null,
      },
      ram: [],
      peripherals: [],
      gpus: [],
    }),
    new Set(),
    new Set(),
    true,
  );
  assert.deepEqual(empty.compatRows, []);
  assert.deepEqual(empty.peripherals, []);
});

test('effect controls matrix hides controls that would lie', () => {
  for (const effect of ['rainbow', 'cycle', 'wave']) {
    const controls = effectControls(effect, 'effect');
    assert.equal(controls.showSwatches, false, effect);
    assert.equal(controls.showGradient, false, effect);
    assert.equal(controls.showSpeed, true, effect);
    assert.equal(controls.showSaturationIllumination, true, effect);
  }
  assert.deepEqual(effectControls('static', 'effect'), {
    showSwatches: true,
    showGradient: false,
    showSpeed: false,
    showSaturationIllumination: true,
  });
  assert.equal(effectControls('breathing', 'effect').showSwatches, true);
  assert.equal(effectControls('breathing', 'effect').showSpeed, true);
  for (const effect of ['custom-rainbow', 'multi-colour', 'gradient']) {
    const controls = effectControls(effect, 'effect');
    assert.equal(controls.showSwatches, false, effect);
    assert.equal(controls.showGradient, true, effect);
    assert.equal(controls.showSpeed, true, effect);
  }
  assert.deepEqual(effectControls('rainbow', 'custom'), {
    showSwatches: false,
    showGradient: true,
    showSpeed: false,
    showSaturationIllumination: true,
  });
});

test('applied snapshot truth: draft match and deselect restore union', () => {
  const snapshot = {
    lighting: { ...INITIAL_LIGHTING, effect: 'rainbow' },
    channels: ['argb1', 'argb2'],
  };
  assert.equal(lightingMatchesSnapshot({ ...INITIAL_LIGHTING }, snapshot), true);
  assert.equal(
    lightingMatchesSnapshot({ ...INITIAL_LIGHTING, speed: 90 }, snapshot),
    false,
  );
  // Colour pick during Rainbow is a stored preference, still synced.
  assert.equal(
    lightingMatchesSnapshot({ ...INITIAL_LIGHTING, color: '#ff0000' }, snapshot),
    true,
  );
  assert.equal(
    lightingMatchesSnapshot({ ...INITIAL_LIGHTING, enabled: false }, snapshot),
    false,
  );
  assert.equal(lightingMatchesSnapshot({ ...INITIAL_LIGHTING }, null), false);
  // Deselect restores the union of applied + snapshot channels.
  assert.deepEqual(
    deselectRestoreChannels(['argb1', 'argb3'], ['argb3'], snapshot),
    ['argb1', 'argb3'],
  );
  assert.deepEqual(deselectRestoreChannels(['argb3'], [], snapshot), []);
});

test('power ON for gradient effects sends raw stops + sat/illum', () => {
  const action = resolvePowerOnAction({
    lastApplied: null,
    lighting: {
      ...INITIAL_LIGHTING,
      enabled: false,
      effect: 'custom-rainbow',
      gradientStops: ['#a020f0', '#00e5ff'],
      saturation: 80,
      illumination: 60,
    },
    backendEffects: ['custom-rainbow', 'multi-colour'],
    selected: ['argb1'],
    controllableChannels: ['argb1'],
    settingsChangedWhileOff: false,
  });
  assert.equal(action.kind, 'custom');
  assert.deepEqual(action.payload, {
    channels: ['argb1'],
    effect: 'custom-rainbow',
    colors: ['#a020f0', '#00e5ff'],
    brightness: 100,
    speed: 50,
    saturation: 80,
    illumination: 60,
  });
});

test('comet controls and board profile passthrough stay honest', () => {
  assert.deepEqual(effectControls('comet', 'effect'), {
    showSwatches: true,
    showGradient: false,
    showSpeed: true,
    showSaturationIllumination: true,
  });
  const view = buildHardwareView(detectFixture(), new Set(['argb1']), new Set(), true);
  assert.equal(view.boardProfiles.length, 1);
  assert.equal(view.boardProfiles[0].status, 'COMPATIBLE');
  assert.equal(view.boardProfiles[0].controllable, false);
  assert.equal(view.boardProfiles[0].physicalTestVerified, false);
  assert.equal(view.adapters.find((a) => a.vendor === 'Colorful').status, 'NOT VERIFIED');
  assert.equal(view.adapters.find((a) => a.vendor === 'Colorful').controllable, false);
});

test('GPU row shows the EVGA GTX 960 as DETECTED ONLY, never controllable', () => {
  const view = buildHardwareView(detectFixture(), new Set(['argb1']), new Set(), true);
  const gpu = view.compatRows.find((row) => row.id.startsWith('gpu-'));
  assert.ok(gpu, 'GPU compat row exists');
  assert.match(gpu.title, /EVGA GeForce GTX 960/);
  assert.equal(gpu.badge, 'DETECTED ONLY');
  assert.equal(gpu.supported, false);
});

import { diagnosticRows } from './nrgb-backend.ts';

test('diagnosticRows shows only fields the backend sent', () => {
  const rows = diagnosticRows({
    ok: true,
    error: null,
    streaming: true,
    channels: ['argb1', 'argb2'],
    conflict: { safeMode: false, vendorApp: null, message: 'Armoury Crate' },
    empty: '',
    nested: { deep: { too: 'deep' } },
  });
  assert.deepEqual(rows, [
    { label: 'streaming', value: 'Yes' },
    { label: 'channels', value: 'argb1, argb2' },
    { label: 'conflict.safeMode', value: 'No' },
    { label: 'conflict.message', value: 'Armoury Crate' },
  ]);
  assert.deepEqual(diagnosticRows(null), []);
  assert.deepEqual(diagnosticRows({ ok: false, error: 'x' }), []);
});

test('compat badge: Corsair RAM reads COMPATIBLE from the backend, not DETECTED ONLY', () => {
  const corsair = {
    locator: 'DIMM_A1',
    manufacturer: 'Corsair',
    partNumber: 'CMW16GX4M2C3200C16',
    capacityMb: 16384,
    brand: 'Corsair Vengeance RGB Pro',
    status: 'COMPATIBLE',
    rgbCapable: true,
  };
  const view = buildHardwareView(
    detectFixture({ ram: [corsair] }),
    new Set(['argb1']),
    new Set(),
    true,
  );
  const row = view.compatRows.find((r) => r.id === 'ram-DIMM_A1');
  assert.equal(row.badge, 'COMPATIBLE');
  assert.equal(row.supported, false);
  // No statusNote sent: the detail carries the status word.
  assert.match(row.detail, /COMPATIBLE$/);
  // COMPATIBLE is not control: RAM stays grey, no ram channel.
  assert.equal(view.devices.find((d) => d.id === 'ram').supported, false);
  assert.ok(!view.controllableChannels.includes('ram'));

  // A backend statusNote, when sent, replaces the status word.
  const noted = buildHardwareView(
    detectFixture({
      ram: [{ ...corsair, statusNote: 'iCUE protocol known, physical test pending' }],
    }),
    new Set(['argb1']),
    new Set(),
    true,
  );
  const notedRow = noted.compatRows.find((r) => r.id === 'ram-DIMM_A1');
  assert.equal(notedRow.badge, 'COMPATIBLE');
  assert.match(notedRow.detail, /iCUE protocol known, physical test pending$/);
});

test('compat badge: ASUS PRIME X570 motherboard reads COMPATIBLE, not DETECTED ONLY', () => {
  const view = buildHardwareView(
    detectFixture({
      controllerPresent: false,
      probeOk: false,
      controllableChannels: [],
      headers: [],
      motherboard: {
        present: true,
        model: 'ASUS PRIME X570-P',
        status: 'COMPATIBLE',
        onboardLeds: 0,
        manufacturer: 'ASUSTeK',
        vendor: 'ASUS',
        rgb12vHeaders: 2,
        rgb12vStatus: 'DETECTED ONLY',
      },
    }),
    new Set(),
    new Set(),
    true,
  );
  const row = view.compatRows.find((r) => r.id === 'motherboard');
  assert.equal(row.badge, 'COMPATIBLE');
  assert.equal(row.supported, false);
  assert.equal(view.devices.find((d) => d.id === 'motherboard').supported, false);
  assert.deepEqual(view.controllableChannels, []);
});

test('compat badge: Razer headset/mousepad labels and backend badges', () => {
  const view = buildHardwareView(
    detectFixture({
      peripherals: [
        { name: 'Razer Kraken Kitty', category: 'headset', present: true, status: 'DETECTED ONLY' },
        { name: 'Razer Firefly V2', category: 'mousepad', present: true, status: 'COMPATIBLE' },
      ],
    }),
    new Set(['argb1']),
    new Set(),
    true,
  );
  const headset = view.compatRows.find((r) => r.title === 'Razer Kraken Kitty');
  assert.equal(headset.detail, 'Headset');
  assert.equal(headset.badge, 'DETECTED ONLY');
  assert.equal(headset.supported, false);
  const mousepad = view.compatRows.find((r) => r.title === 'Razer Firefly V2');
  assert.equal(mousepad.detail, 'Mousepad');
  assert.equal(mousepad.badge, 'COMPATIBLE');
  assert.equal(mousepad.supported, false);
});

test('compat badge: VERIFIED never shows when controllable is false', () => {
  // Every backend status claims VERIFIED, but nothing is actually
  // controllable: safe mode, RAM not RGB-capable, one peripheral
  // unverified (group gate), GPU control unverified.
  const view = buildHardwareView(
    detectFixture({
      conflict: { safeMode: true, vendorApp: 'Armoury Crate', message: null },
      ram: [
        {
          locator: 'DIMM_A1',
          manufacturer: 'Corsair',
          partNumber: 'CMW16GX4M2C3200C16',
          capacityMb: 16384,
          brand: 'Corsair Vengeance RGB Pro',
          status: 'VERIFIED',
          rgbCapable: false,
        },
      ],
      peripherals: [
        { name: 'Razer Kraken Kitty', category: 'headset', present: true, status: 'VERIFIED' },
        { name: 'Bloody MS68', category: 'keyboard', present: true, status: 'DETECTED ONLY' },
      ],
      gpus: [
        {
          name: 'NVIDIA GeForce GTX 960', vendor: 'EVGA',
          model: 'GeForce GTX 960',
          hardwareId: 'PCI\\VEN_10DE&DEV_1401&SUBSYS_29643842',
          status: 'VERIFIED', present: true, controllable: false,
          rgbVerified: false, note: '',
        },
      ],
    }),
    new Set(),
    new Set(),
    true,
  );
  assert.deepEqual(view.controllableChannels, []);
  assert.ok(view.compatRows.length > 0);
  assert.ok(
    view.compatRows.every((row) => row.supported || row.badge !== 'VERIFIED'),
    'no unsupported row may carry a VERIFIED badge',
  );
  const byId = Object.fromEntries(view.compatRows.map((r) => [r.id, r]));
  assert.equal(byId.motherboard.badge, 'DETECTED ONLY');
  assert.equal(byId['ram-DIMM_A1'].badge, 'DETECTED ONLY');
  assert.equal(byId['peripheral-0'].badge, 'DETECTED ONLY');
  assert.equal(byId['gpu-0'].badge, 'DETECTED ONLY');
  assert.ok(view.peripherals.every((p) => p.statusLabel !== 'VERIFIED'));
});

import { Headphones, RectangleHorizontal } from 'lucide-react';

test('peripheral hub data: headset/mousepad category, icon and label', () => {
  const view = buildHardwareView(
    detectFixture({
      peripherals: [
        { name: 'Razer Kraken Kitty', category: 'headset', present: true, status: 'DETECTED ONLY' },
        { name: 'HP OMEN Mindframe', category: 'headphones', present: true, status: 'DETECTED ONLY' },
        { name: 'Razer Firefly V2', category: 'mousepad', present: true, status: 'COMPATIBLE' },
        { name: 'SteelSeries QcK Prism', category: 'mouse-pad', present: true, status: 'DETECTED ONLY' },
      ],
    }),
    new Set(['argb1']),
    new Set(),
    true,
  );
  assert.deepEqual(
    view.peripherals.map((p) => [p.category, p.categoryLabel]),
    [
      ['headset', 'Headset'],
      ['headset', 'Headset'],
      ['mousepad', 'Mousepad'],
      ['mousepad', 'Mousepad'],
    ],
  );
  assert.equal(view.peripherals[0].icon, Headphones);
  assert.equal(view.peripherals[1].icon, Headphones);
  assert.equal(view.peripherals[2].icon, RectangleHorizontal);
  // Detected-only group: no fake control, no peripherals channel.
  assert.ok(view.peripherals.every((p) => !p.controllable));
  assert.ok(!view.controllableChannels.includes('peripherals'));
  // The shared label helper agrees for every spelling.
  assert.equal(peripheralCategoryLabel('HEADSET'), 'Headset');
  assert.equal(peripheralCategoryLabel('headphones'), 'Headset');
  assert.equal(peripheralCategoryLabel('mouse_pad'), 'Mousepad');
  assert.equal(peripheralCategoryLabel('keyboard'), 'Keyboard');
  assert.equal(peripheralCategoryLabel(''), 'Peripheral');

  // Every present peripheral VERIFIED: the grouped channel opens
  // and each row (headset included) is honestly controllable.
  const verified = buildHardwareView(
    detectFixture({
      peripherals: [
        { name: 'Razer Kraken Kitty', category: 'headset', present: true, status: 'VERIFIED' },
        { name: 'Bloody MS68', category: 'keyboard', present: true, status: 'VERIFIED' },
      ],
    }),
    new Set(['peripherals']),
    new Set(['peripherals']),
    true,
  );
  assert.ok(verified.controllableChannels.includes('peripherals'));
  assert.ok(verified.peripherals.every((p) => p.controllable));
  assert.ok(verified.peripherals.every((p) => p.statusLabel === 'VERIFIED'));
  const device = verified.devices.find((d) => d.id === 'peripherals');
  assert.equal(device.supported, true);
  assert.equal(device.enabled, true);
  assert.equal(device.statusLabel, 'Synced');
});
