'use strict';

// Pure validation + settings-store logic for the Electron main process.
// Kept free of Electron imports so it can be unit-tested with plain Node
// (mock backend, no hardware). main.js owns IPC, the backend child
// process and power events; everything here is deterministic.

const fs = require('fs');
const path = require('path');

const SETTING_KEYS = ['startup', 'restore', 'sleep', 'lowcpu'];

const DEFAULT_SETTINGS = Object.freeze({
  startup: false,
  restore: false,
  sleep: false,
  lowcpu: false,
});

function isRecord(value) {
  return Boolean(value) && typeof value === 'object' && !Array.isArray(value);
}

/**
 * Validate a (possibly partial) settings patch. Only known keys, only
 * real booleans — anything else is an error, never silently coerced.
 * Returns { ok: true, patch } or { ok: false, error }.
 */
function validateSettingsPatch(payload) {
  if (!isRecord(payload)) return { ok: false, error: 'Invalid settings request' };
  const patch = {};
  for (const [key, value] of Object.entries(payload)) {
    if (!SETTING_KEYS.includes(key)) {
      return { ok: false, error: `Unknown setting: ${key}` };
    }
    if (typeof value !== 'boolean') {
      return { ok: false, error: `Setting "${key}" must be true or false` };
    }
    patch[key] = value;
  }
  if (Object.keys(patch).length === 0) {
    return { ok: false, error: 'No settings to update' };
  }
  return { ok: true, patch };
}

/** Fill a raw parsed settings object with safe defaults (all OFF). */
function normalizeSettings(raw) {
  const settings = { ...DEFAULT_SETTINGS };
  if (isRecord(raw)) {
    for (const key of SETTING_KEYS) {
      if (typeof raw[key] === 'boolean') settings[key] = raw[key];
    }
  }
  return settings;
}

function settingsFilePath(userDataDir) {
  return path.join(userDataDir, 'nrgb-settings.json');
}

/**
 * Read settings from disk. A missing file is a fresh install (all OFF);
 * a corrupt/unreadable file is reported as an error with defaults so
 * the UI can say so instead of pretending the values are real.
 */
function readSettings(userDataDir) {
  const file = settingsFilePath(userDataDir);
  let text;
  try {
    text = fs.readFileSync(file, 'utf8');
  } catch (err) {
    if (err.code === 'ENOENT') return { ok: true, settings: { ...DEFAULT_SETTINGS } };
    return {
      ok: false,
      settings: { ...DEFAULT_SETTINGS },
      error: `Could not read settings: ${err.message}`,
    };
  }
  try {
    return { ok: true, settings: normalizeSettings(JSON.parse(text)) };
  } catch (err) {
    return {
      ok: false,
      settings: { ...DEFAULT_SETTINGS },
      error: `Settings file is corrupt: ${err.message}`,
    };
  }
}

/** Atomic write: temp file in the same directory, then rename over. */
function writeSettings(userDataDir, settings) {
  const file = settingsFilePath(userDataDir);
  const normalized = normalizeSettings(settings);
  fs.mkdirSync(userDataDir, { recursive: true });
  const tmp = `${file}.${process.pid}.tmp`;
  try {
    fs.writeFileSync(tmp, `${JSON.stringify(normalized, null, 2)}\n`, 'utf8');
    fs.renameSync(tmp, file);
  } catch (err) {
    try {
      fs.unlinkSync(tmp);
    } catch {
      // temp file may never have been created
    }
    throw err;
  }
  return normalized;
}

// ---------------------------------------------------------------------------
// Payload validation — the renderer is not trusted with hardware commands.
// ---------------------------------------------------------------------------

function validChannels(value) {
  if (!Array.isArray(value) || value.length === 0 || value.length > 16) return null;
  const channels = [];
  for (const channel of value) {
    if (typeof channel !== 'string' || !/^[A-Za-z0-9_-]{1,32}$/.test(channel)) return null;
    if (!channels.includes(channel)) channels.push(channel);
  }
  return channels;
}

function clampPercent(value) {
  const number = Number(value);
  if (!Number.isFinite(number)) return null;
  return Math.min(100, Math.max(0, Math.round(number)));
}

function validEffect(value) {
  return typeof value === 'string' && /^[A-Za-z0-9 _-]{1,64}$/.test(value)
    ? value
    : null;
}

function validColor(value) {
  return typeof value === 'string' && /^#[0-9a-fA-F]{6}$/.test(value)
    ? value.toUpperCase()
    : null;
}

/** 2–8 hex colours for a custom gradient; anything else is rejected. */
function validColors(value) {
  if (!Array.isArray(value) || value.length < 2 || value.length > 8) return null;
  const colors = [];
  for (const entry of value) {
    const color = validColor(entry);
    if (!color) return null;
    colors.push(color);
  }
  return colors;
}

/**
 * Profile names become filenames on the backend side, so keep them to a
 * safe alphabet: no path separators, no leading dot, max 64 chars.
 */
function validProfileName(value) {
  if (typeof value !== 'string') return null;
  const name = value.trim();
  if (name.length === 0 || name.length > 64) return null;
  if (!/^[A-Za-z0-9][A-Za-z0-9 _.-]*$/.test(name)) return null;
  if (name.includes('..')) return null;
  return name;
}

/**
 * Build the backend command for a profile/custom IPC call, or return an
 * error. Accepts the flat shape the renderer sends
 * ({ name, channels, effect, color, brightness, speed }) and, for
 * profile-save, a nested { name, profile: { ... } } variant.
 */
// Read-only / release / stream-stop operations (protocol 1.1): no payload
// is accepted, so nothing unvalidated can ride along to the backend.
// releaseOwnership only drops local backend selection state; it
// sends no lighting command.
const PAYLOAD_FREE_KINDS = Object.freeze([
  'stream-stop',
  'profile-list',
  'getCapabilities',
  'getDevices',
  'getEffects',
  'getStatus',
  'getConflicts',
  'releaseOwnership',
]);

function buildBackendCommand(kind, payload) {
  if (PAYLOAD_FREE_KINDS.includes(kind)) {
    return { ok: true, command: { cmd: kind } };
  }
  if (!isRecord(payload)) return { ok: false, error: 'Invalid request' };

  if (kind === 'profile-load' || kind === 'profile-apply' || kind === 'profile-delete') {
    const name = validProfileName(payload.name);
    if (!name) return { ok: false, error: 'Invalid profile name' };
    return { ok: true, command: { cmd: kind, name } };
  }

  if (kind === 'profile-save') {
    const name = validProfileName(payload.name);
    if (!name) return { ok: false, error: 'Invalid profile name' };
    const body = isRecord(payload.profile) ? payload.profile : payload;
    const channels = validChannels(body.channels);
    if (!channels) return { ok: false, error: 'No valid channels selected' };
    const brightness = clampPercent(body.brightness);
    if (brightness === null) return { ok: false, error: 'Invalid brightness' };
    const command = { cmd: 'profile-save', name, channels, brightness };
    if (body.effect !== undefined) {
      const effect = validEffect(body.effect);
      if (!effect) return { ok: false, error: 'Invalid effect' };
      command.effect = effect;
    }
    if (body.color !== undefined) {
      const color = validColor(body.color);
      if (!color) return { ok: false, error: 'Invalid colour' };
      command.color = color;
    }
    if (body.colors !== undefined) {
      const colors = validColors(body.colors);
      if (!colors) return { ok: false, error: 'Invalid colours (need 2-8 hex colours)' };
      command.colors = colors;
    }
    if (command.effect === undefined && command.colors === undefined) {
      return { ok: false, error: 'Profile needs an effect or custom colours' };
    }
    if (body.speed !== undefined) {
      const speed = clampPercent(body.speed);
      if (speed === null) return { ok: false, error: 'Invalid speed' };
      command.speed = speed;
    }
    if (body.saturation !== undefined) {
      const saturation = clampPercent(body.saturation);
      if (saturation === null) return { ok: false, error: 'Invalid saturation' };
      command.saturation = saturation;
    }
    if (body.illumination !== undefined) {
      const illumination = clampPercent(body.illumination);
      if (illumination === null) return { ok: false, error: 'Invalid illumination' };
      command.illumination = illumination;
    }
    return { ok: true, command };
  }

  if (kind === 'custom-apply') {
    const channels = validChannels(payload.channels);
    if (!channels) return { ok: false, error: 'No valid channels selected' };
    const colors = validColors(payload.colors);
    if (!colors) return { ok: false, error: 'Invalid colours (need 2-8 hex colours)' };
    const brightness = clampPercent(payload.brightness);
    if (brightness === null) return { ok: false, error: 'Invalid brightness' };
    const command = { cmd: 'custom-apply', channels, colors, brightness };
    if (payload.effect !== undefined) {
      const effect = validEffect(payload.effect);
      if (
        !effect ||
        !['custom', 'custom-rainbow', 'multi-colour', 'multi-color', 'gradient', 'per-led'].includes(effect)
      ) {
        return { ok: false, error: 'Invalid gradient effect' };
      }
      command.effect = effect;
    }
    if (payload.speed !== undefined) {
      const speed = clampPercent(payload.speed);
      if (speed === null) return { ok: false, error: 'Invalid speed' };
      command.speed = speed;
    }
    if (payload.saturation !== undefined) {
      const saturation = clampPercent(payload.saturation);
      if (saturation === null) return { ok: false, error: 'Invalid saturation' };
      command.saturation = saturation;
    }
    if (payload.illumination !== undefined) {
      const illumination = clampPercent(payload.illumination);
      if (illumination === null) return { ok: false, error: 'Invalid illumination' };
      command.illumination = illumination;
    }
    return { ok: true, command };
  }

  if (kind === 'peripheral-apply') {
    // Razer Chroma SDK apply: category + static/off hi. Backend
    // present Razer device ki jaanch phir bhi karta hai.
    const category = payload.category;
    if (!['keyboard', 'mouse', 'headset', 'mousepad'].includes(category)) {
      return { ok: false, error: 'Invalid peripheral category' };
    }
    if (!['static', 'off'].includes(payload.effect)) {
      return { ok: false, error: 'Peripheral SDK apply supports static/off only' };
    }
    const color = validColor(payload.color);
    if (!color) return { ok: false, error: 'Invalid colour' };
    const brightness = clampPercent(payload.brightness);
    if (brightness === null) return { ok: false, error: 'Invalid brightness' };
    return {
      ok: true,
      command: {
        cmd: 'peripheral-apply',
        category,
        effect: payload.effect,
        color,
        brightness,
      },
    };
  }

  return { ok: false, error: `Unknown command: ${kind}` };
}

/** Only web links may leave the app; file:/app:/custom schemes never do. */
function isSafeExternalUrl(value) {
  if (typeof value !== 'string') return false;
  try {
    const url = new URL(value);
    return url.protocol === 'http:' || url.protocol === 'https:';
  } catch {
    return false;
  }
}

/** Keep only channel names the caller actually asked about. */
function filterChannels(value, allowed) {
  if (!Array.isArray(value)) return [];
  // Only channels that were actually requested, each at most once:
  // a duplicate confirmation must not inflate the applied count.
  return [...new Set(value.filter((channel) => allowed.includes(channel)))];
}

// ---------------------------------------------------------------------------
// Performance profile (owner-measured 227.7 MB total, CPU 0%, Neuro
// Engine 1.6 MB — the memory is Electron's, not the engine's). The UI
// is one small static page, so: software paint of a steps()-quantized
// preview, no extensions/component updates/background networking,
// tiny caches, one renderer, and a capped renderer heap.
// enable-low-end-device-mode shrinks Chromium's raster/cache budgets
// for this fixed-size UI: measured on Linux/Electron with the real
// dashboard up, total PSS 364 MB -> 299 MB (renderer 174 -> 108 MB)
// and the rendered frame was pixel-identical. Windows numbers will
// differ; re-measure there before quoting a saving. Applied in
// main.js before app ready; unit-tested here so it cannot regress.
// ---------------------------------------------------------------------------
const ELECTRON_PERF = Object.freeze({
  disableHardwareAcceleration: true,
  switches: Object.freeze([
    [
      'disable-features',
      'Translate,MediaRouter,OptimizationHints,AutofillServerCommunication,' +
        'CertificateTransparencyComponentUpdater,InterestFeedContentSuggestions',
    ],
    ['enable-low-end-device-mode'],
    ['disable-extensions'],
    ['disable-component-update'],
    ['disable-background-networking'],
    ['no-first-run'],
    ['disk-cache-size', '1048576'],
    ['media-cache-size', '1048576'],
    ['renderer-process-limit', '1'],
    ['js-flags', '--max-old-space-size=128'],
  ]),
  webPreferences: Object.freeze({
    backgroundThrottling: true,
    spellcheck: false,
  }),
  // Renderer frame rate while the window is hidden/minimised vs visible.
  hiddenFrameRate: 1,
  visibleFrameRate: 60,
});

module.exports = {
  ELECTRON_PERF,
  PAYLOAD_FREE_KINDS,
  SETTING_KEYS,
  DEFAULT_SETTINGS,
  isRecord,
  validateSettingsPatch,
  normalizeSettings,
  settingsFilePath,
  readSettings,
  writeSettings,
  validChannels,
  clampPercent,
  validEffect,
  validColor,
  validColors,
  validProfileName,
  buildBackendCommand,
  filterChannels,
  isSafeExternalUrl,
};
