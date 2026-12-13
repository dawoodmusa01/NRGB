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
// Read-only / release operations (backend protocol 1.0): no payload
// is accepted, so nothing unvalidated can ride along to the backend.
// releaseOwnership only drops local backend selection state; it
// sends no lighting command.
const PAYLOAD_FREE_KINDS = Object.freeze([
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
    if (payload.speed !== undefined) {
      const speed = clampPercent(payload.speed);
      if (speed === null) return { ok: false, error: 'Invalid speed' };
      command.speed = speed;
    }
    return { ok: true, command };
  }

  return { ok: false, error: `Unknown command: ${kind}` };
}

/** Keep only channel names the caller actually asked about. */
function filterChannels(value, allowed) {
  if (!Array.isArray(value)) return [];
  // Only channels that were actually requested, each at most once:
  // a duplicate confirmation must not inflate the applied count.
  return [...new Set(value.filter((channel) => allowed.includes(channel)))];
}

module.exports = {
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
};
