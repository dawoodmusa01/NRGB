const {
  app,
  BrowserWindow,
  shell,
  protocol,
  net,
  ipcMain,
  powerMonitor,
} = require('electron');
const path = require('path');
const { spawn } = require('child_process');
const { pathToFileURL } = require('url');
const {
  DEFAULT_SETTINGS,
  validateSettingsPatch,
  readSettings,
  writeSettings,
  validChannels,
  clampPercent,
  validEffect,
  validColor,
  buildBackendCommand,
  filterChannels,
  isSafeExternalUrl,
  ELECTRON_PERF,
} = require('./nrgb-core');

// Serve the static Next.js export over app:// so its absolute /_next asset
// paths resolve correctly inside Electron (they would break under file://).
// Memory first: drop the GPU process and unused Chromium services
// before anything starts (see ELECTRON_PERF in nrgb-core.js).
if (ELECTRON_PERF.disableHardwareAcceleration) app.disableHardwareAcceleration();
for (const [name, value] of ELECTRON_PERF.switches) {
  if (value === undefined) app.commandLine.appendSwitch(name);
  else app.commandLine.appendSwitch(name, value);
}

// One window, one renderer: a second launch focuses the existing
// window instead of doubling the app's memory footprint.
const gotSingleInstanceLock = app.requestSingleInstanceLock();
if (!gotSingleInstanceLock) app.quit();

protocol.registerSchemesAsPrivileged([
  { scheme: 'app', privileges: { standard: true, secure: true, supportFetchAPI: true } },
]);

function registerAppProtocol() {
  const root = path.join(__dirname, '..', 'out');
  protocol.handle('app', (request) => {
    const url = new URL(request.url);
    let rel;
    try {
      rel = decodeURIComponent(url.pathname);
    } catch {
      return new Response('Bad request', { status: 400 });
    }
    if (rel === '/' || rel === '') rel = '/index.html';
    const filePath = path.resolve(root, `.${rel}`);
    const relativePath = path.relative(root, filePath);
    if (
      relativePath === '..' ||
      relativePath.startsWith(`..${path.sep}`) ||
      path.isAbsolute(relativePath)
    ) {
      return new Response('Forbidden', { status: 403 });
    }
    return net.fetch(pathToFileURL(filePath).toString());
  });
}

// ---------------------------------------------------------------------------
// Settings: userData/nrgb-settings.json, every toggle OFF by default.
// The renderer only ever sees validated values; a failed read/write is
// reported as an error, never dressed up as success.
// ---------------------------------------------------------------------------

let currentSettings = { ...DEFAULT_SETTINGS };

function userDataDir() {
  return app.getPath('userData');
}

function loadSettings() {
  const result = readSettings(userDataDir());
  currentSettings = result.settings;
  if (!result.ok) console.error('[nrgb] settings:', result.error);
  return result;
}

function applyLoginItem(startup) {
  app.setLoginItemSettings(
    startup
      ? { openAtLogin: true, args: ['--hidden'] }
      : { openAtLogin: false },
  );
}

// ---------------------------------------------------------------------------
// Backend process: nrgb-backend.exe, line-delimited JSON over stdin/stdout.
// One command at a time (the protocol has no request ids), every failure is
// turned into a clean { ok: false, error } reply — a missing or crashing
// backend must never take the app down with it.
// ---------------------------------------------------------------------------

const COMMAND_TIMEOUT_MS = 20000;
const PING_TIMEOUT_MS = 5000;

let backendProc = null;
let backendReady = null; // Promise<void> once spawned + ping answered
let stdoutBuffer = '';
let stderrTail = '';
const pending = []; // FIFO of { resolve, reject, timer, cmd }
let commandChain = Promise.resolve();

// Last lighting the backend confirmed it applied, so sleep can turn
// exactly those channels off and resume can put the same thing back.
// { command, channels } where command is the full backend command.
let lastSuccessfulApply = null;
let lightsOffForSleep = false;
// Streaming was active when the PC suspended (sleep setting OFF):
// resume re-applies the last confirmed payload so the stream
// restarts instead of leaving the last frame frozen.
let streamStoppedForSleep = false;

function backendPath() {
  if (process.env.NRGB_BACKEND_PATH) return process.env.NRGB_BACKEND_PATH;
  if (app.isPackaged) {
    return path.join(process.resourcesPath, 'backend', 'nrgb-backend.exe');
  }
  return path.join(__dirname, '..', 'backend', 'nrgb-backend.exe');
}

function failAllPending(message) {
  while (pending.length > 0) {
    const entry = pending.shift();
    clearTimeout(entry.timer);
    entry.reject(new Error(message));
  }
}

function stopBackend() {
  const proc = backendProc;
  backendProc = null;
  backendReady = null;
  stdoutBuffer = '';
  if (proc && !proc.killed) {
    try {
      proc.kill();
    } catch {
      // already gone
    }
  }
}

const STDOUT_BUFFER_CAP = 1024 * 1024;

function handleStdout(chunk) {
  stdoutBuffer += chunk.toString('utf8');
  // Cap: a malformed backend must not grow this buffer without
  // bound. Over the cap with no complete line, the protocol is
  // desynced anyway — restart the backend and fail pending work
  // honestly instead of accumulating memory.
  if (stdoutBuffer.length > STDOUT_BUFFER_CAP && !stdoutBuffer.includes('\n')) {
    console.error('[nrgb-backend] stdout exceeded cap without a line; restarting');
    stdoutBuffer = '';
    failAllPending('Neuro Engine sent an oversized response and was restarted');
    stopBackend();
    return;
  }
  let newlineIndex = stdoutBuffer.indexOf('\n');
  while (newlineIndex !== -1) {
    const line = stdoutBuffer.slice(0, newlineIndex).trim();
    stdoutBuffer = stdoutBuffer.slice(newlineIndex + 1);
    newlineIndex = stdoutBuffer.indexOf('\n');
    if (!line) continue;
    let message;
    try {
      message = JSON.parse(line);
    } catch {
      // Not protocol output (banner/log line) — ignore, never desync on it.
      console.error('[nrgb-backend] non-JSON stdout:', line.slice(0, 200));
      continue;
    }
    const entry = pending.shift();
    if (!entry) {
      console.error('[nrgb-backend] response with no pending command:', line.slice(0, 200));
      continue;
    }
    clearTimeout(entry.timer);
    entry.resolve(message);
  }
}

function spawnBackend() {
  const exe = backendPath();
  let dataDir = null;
  try {
    dataDir = userDataDir();
  } catch (err) {
    console.error('[nrgb] could not resolve userData dir:', err.message);
  }
  let proc;
  try {
    proc = spawn(exe, [], {
      stdio: ['pipe', 'pipe', 'pipe'],
      windowsHide: true,
      // Profiles and any other backend state live next to the app's
      // own settings, not wherever the process happened to start.
      env: dataDir ? { ...process.env, NRGB_DATA_DIR: dataDir } : process.env,
    });
  } catch (err) {
    throw new Error(`Neuro Engine unavailable: could not start ${path.basename(exe)} (${err.message})`);
  }
  backendProc = proc;
  stderrTail = '';

  proc.stdout.on('data', handleStdout);
  proc.stderr.on('data', (chunk) => {
    stderrTail = (stderrTail + chunk.toString('utf8')).slice(-500);
  });
  proc.stdin.on('error', () => {
    // EPIPE etc. — the exit handler below reports it cleanly.
  });
  proc.on('error', (err) => {
    const detail =
      err.code === 'ENOENT'
        ? 'backend executable not found'
        : err.code === 'ENOEXEC' || err.code === 'EACCES'
          ? 'backend could not be started on this system'
          : err.message;
    if (backendProc === proc) {
      backendProc = null;
      backendReady = null;
    }
    failAllPending(`Neuro Engine unavailable: ${detail}`);
  });
  proc.on('exit', (code, signal) => {
    if (backendProc === proc) {
      backendProc = null;
      backendReady = null;
    }
    const detail = stderrTail.trim() ? ` — ${stderrTail.trim().split('\n').pop()}` : '';
    failAllPending(
      `Neuro Engine stopped unexpectedly (exit ${code === null ? signal : code})${detail}`,
    );
  });
  return proc;
}

function rawSend(command, timeoutMs) {
  return new Promise((resolve, reject) => {
    const proc = backendProc;
    if (!proc || proc.killed || !proc.stdin.writable) {
      reject(new Error('Neuro Engine unavailable: process is not running'));
      return;
    }
    const entry = { resolve, reject, cmd: command.cmd, timer: null };
    entry.timer = setTimeout(() => {
      const index = pending.indexOf(entry);
      if (index !== -1) pending.splice(index, 1);
      // A late reply would desync the FIFO — restart the backend instead.
      stopBackend();
      reject(new Error(`Neuro Engine did not answer "${command.cmd}" in time`));
    }, timeoutMs);
    pending.push(entry);
    proc.stdin.write(`${JSON.stringify(command)}\n`, (err) => {
      if (err) {
        const index = pending.indexOf(entry);
        if (index !== -1) pending.splice(index, 1);
        clearTimeout(entry.timer);
        reject(
          new Error(
            err.code === 'EPIPE'
              ? 'Neuro Engine unavailable: process stopped before answering'
              : `Neuro Engine unavailable: ${err.message}`,
          ),
        );
      }
    });
  });
}

function ensureBackend() {
  if (backendReady) return backendReady;
  backendReady = (async () => {
    spawnBackend();
    await rawSend({ cmd: 'ping' }, PING_TIMEOUT_MS);
  })();
  // A failed start must not poison later attempts.
  backendReady.catch(() => {
    stopBackend();
  });
  return backendReady;
}

function sendCommand(command, timeoutMs = COMMAND_TIMEOUT_MS) {
  const run = async () => {
    await ensureBackend();
    return rawSend(command, timeoutMs);
  };
  // Serialize: exactly one outstanding command at any moment.
  const result = commandChain.then(run, run);
  commandChain = result.catch(() => {});
  return result;
}

// ---------------------------------------------------------------------------
// Sleep handling: with the sleep setting ON, suspend turns the channels
// of the last successful apply off; resume re-applies that exact payload.
// Failures are logged, never fatal — the machine is going to sleep.
// ---------------------------------------------------------------------------

function rememberSuccessfulApply(command, appliedChannels) {
  if (!Array.isArray(appliedChannels) || appliedChannels.length === 0) return;
  lastSuccessfulApply = {
    command: { ...command, channels: [...appliedChannels] },
    channels: [...appliedChannels],
  };
  lightsOffForSleep = false;
}

function forgetRestoredChannels(restoredChannels) {
  if (!lastSuccessfulApply) return;
  const remaining = lastSuccessfulApply.channels.filter(
    (channel) => !restoredChannels.includes(channel),
  );
  if (remaining.length === 0) {
    lastSuccessfulApply = null;
    lightsOffForSleep = false;
  } else {
    lastSuccessfulApply = {
      command: { ...lastSuccessfulApply.command, channels: remaining },
      channels: remaining,
    };
  }
}

function registerPowerEvents() {
  powerMonitor.on('suspend', () => {
    // Streaming always stops on sleep. With the sleep setting OFF
    // that is a stream-stop (no lighting command, last frame stays
    // lit); the backend is never spawned just for suspend.
    if (!currentSettings.sleep) {
      if (!backendProc || backendProc.killed) return;
      sendCommand({ cmd: 'stream-stop' })
        .then((response) => {
          streamStoppedForSleep =
            Boolean(response) && response.wasStreaming === true;
        })
        .catch((err) =>
          console.error('[nrgb] stream-stop on sleep failed:', err.message),
        );
      return;
    }
    if (!lastSuccessfulApply) return;
    const { command, channels } = lastSuccessfulApply;
    lightsOffForSleep = true;
    sendCommand({
      cmd: 'apply',
      channels,
      effect: 'off',
      color: validColor(command.color) || '#000000',
      brightness: 0,
      speed: clampPercent(command.speed) ?? 0,
      saturation: 100,
      illumination: 50,
    })
      .then((response) => {
        if (!response || response.ok !== true) {
          console.error(
            '[nrgb] lights-off on sleep failed:',
            (response && response.error) || 'invalid backend response',
          );
        }
      })
      .catch((err) => console.error('[nrgb] lights-off on sleep failed:', err.message));
  });

  powerMonitor.on('resume', () => {
    if (streamStoppedForSleep && lastSuccessfulApply) {
      streamStoppedForSleep = false;
      const { command } = lastSuccessfulApply;
      // A manual power-off stays off across sleep.
      if (command.effect !== 'off') {
        sendCommand({ ...command })
          .then((response) => {
            if (!response || response.ok !== true) {
              console.error(
                '[nrgb] stream re-apply after resume failed:',
                (response && response.error) || 'invalid backend response',
              );
            }
          })
          .catch((err) =>
            console.error('[nrgb] stream re-apply after resume failed:', err.message),
          );
      }
      return;
    }
    streamStoppedForSleep = false;
    if (!lightsOffForSleep || !lastSuccessfulApply) return;
    lightsOffForSleep = false;
    if (!currentSettings.sleep) return;
    const { command } = lastSuccessfulApply;
    sendCommand({ ...command })
      .then((response) => {
        if (!response || response.ok !== true) {
          console.error(
            '[nrgb] re-apply after resume failed:',
            (response && response.error) || 'invalid backend response',
          );
        }
      })
      .catch((err) => console.error('[nrgb] re-apply after resume failed:', err.message));
  });
}

// ---------------------------------------------------------------------------
// IPC
// ---------------------------------------------------------------------------

function unavailableDetect(error) {
  return {
    ok: false,
    version: app.getVersion(),
    controllerPresent: false,
    probeOk: false,
    firmware: null,
    argbChannels: 0,
    controllableChannels: [],
    headers: [],
    motherboard: { present: false, model: null, status: 'not-detected' },
    ram: [],
    peripherals: [],
    conflict: { safeMode: false, vendorApp: null, message: null },
    statusMessage: 'Controller not detected — Neuro Engine unavailable.',
    effects: [],
    backendUnavailable: true,
    error,
  };
}

/**
 * Pass a validated profile/custom command to the backend and hand the
 * real answer back. Channel lists are filtered to what was asked for;
 * nothing is invented when the backend fails.
 */
async function passThrough(kind, payload) {
  const built = buildBackendCommand(kind, payload);
  if (!built.ok) {
    return { ok: false, appliedChannels: [], skippedChannels: [], error: built.error };
  }
  const { command } = built;
  try {
    const response = await sendCommand(command);
    if (!response || typeof response !== 'object') {
      return {
        ok: false,
        appliedChannels: [],
        skippedChannels: [],
        error: 'Invalid Neuro Engine response',
      };
    }
    const askedChannels = Array.isArray(command.channels) ? command.channels : null;
    const result = {
      ...response,
      ok: response.ok === true,
      error: typeof response.error === 'string' ? response.error : null,
    };
    if (Array.isArray(response.appliedChannels)) {
      result.appliedChannels = askedChannels
        ? filterChannels(response.appliedChannels, askedChannels)
        : kind === 'peripheral-apply'
          ? response.appliedChannels.filter(
              (c) => c === `peripheral-${command.category}`,
            )
          : response.appliedChannels.filter((c) => typeof c === 'string');
    }
    if (Array.isArray(response.skippedChannels)) {
      result.skippedChannels = askedChannels
        ? filterChannels(response.skippedChannels, askedChannels)
        : response.skippedChannels.filter((c) => typeof c === 'string');
    }
    // Lighting commands (custom/profile apply) need the same explicit
    // confirmation as apply: ok:true with no confirmed channel is a
    // failure, never a false "Synced". Profile save/list/load/delete
    // light nothing, so they are not held to this rule. For
    // profile-apply the requested channels live in the profile, so
    // any confirmed channel counts; custom-apply was already
    // filtered to the requested channels above.
    if (
      (kind === 'custom-apply' ||
        kind === 'profile-apply' ||
        kind === 'peripheral-apply') &&
      result.ok &&
      (!Array.isArray(result.appliedChannels) || result.appliedChannels.length === 0)
    ) {
      result.ok = false;
      result.appliedChannels = [];
      if (!result.error) {
        result.error =
          'Neuro Engine reported success but did not confirm any applied channel';
      }
    }
    // A profile/custom apply that really lit channels becomes the
    // payload sleep/resume works with. For profile-apply the command
    // itself carries no lighting, so only remember it when the
    // backend echoes the profile it applied.
    if (result.ok && Array.isArray(result.appliedChannels) && result.appliedChannels.length > 0) {
      if (kind === 'custom-apply') {
        rememberSuccessfulApply(command, result.appliedChannels);
      } else if (kind === 'peripheral-apply') {
        // SDK peripheral: motherboard sleep-replay mein nahi jata.
      } else if (kind === 'profile-apply' && response.profile && typeof response.profile === 'object') {
        const profile = response.profile;
        const replay = buildBackendCommand(
          Array.isArray(profile.colors) && profile.colors.length >= 2 ? 'custom-apply' : 'profile-save',
          Array.isArray(profile.colors) && profile.colors.length >= 2
            ? { ...profile, channels: result.appliedChannels }
            : { name: command.name, ...profile, channels: result.appliedChannels },
        );
        if (replay.ok && replay.command.cmd === 'custom-apply') {
          rememberSuccessfulApply(replay.command, result.appliedChannels);
        } else if (replay.ok && validEffect(profile.effect) && validColor(profile.color)) {
          rememberSuccessfulApply(
            {
              cmd: 'apply',
              channels: result.appliedChannels,
              effect: profile.effect,
              color: validColor(profile.color),
              brightness: clampPercent(profile.brightness) ?? 0,
              speed: clampPercent(profile.speed) ?? 0,
              saturation: clampPercent(profile.saturation) ?? 100,
              illumination: clampPercent(profile.illumination) ?? 50,
            },
            result.appliedChannels,
          );
        }
      }
    }
    return result;
  } catch (err) {
    return {
      ok: false,
      appliedChannels: [],
      skippedChannels: [],
      error: err.message,
      backendUnavailable: true,
    };
  }
}

function registerIpc() {
  ipcMain.handle('nrgb:get-settings', async () => {
    const result = loadSettings();
    return { ok: result.ok, settings: result.settings, error: result.error || null };
  });

  ipcMain.handle('nrgb:set-settings', async (_event, payload) => {
    const validated = validateSettingsPatch(payload);
    if (!validated.ok) {
      return { ok: false, settings: currentSettings, error: validated.error };
    }
    const next = { ...currentSettings, ...validated.patch };
    const startupChanged = next.startup !== currentSettings.startup;
    try {
      if (startupChanged) applyLoginItem(next.startup);
      currentSettings = writeSettings(userDataDir(), next);
    } catch (err) {
      // Roll the login item back so OS state and the file agree.
      if (startupChanged) {
        try {
          applyLoginItem(currentSettings.startup);
        } catch {
          // best effort only; the original error is what matters
        }
      }
      return {
        ok: false,
        settings: currentSettings,
        error: `Could not save settings: ${err.message}`,
      };
    }
    return { ok: true, settings: currentSettings, error: null };
  });

  ipcMain.handle('nrgb:detect', async () => {
    try {
      const response = await sendCommand({ cmd: 'detect' });
      if (!response || typeof response !== 'object') {
        return unavailableDetect('Neuro Engine returned an invalid detect response');
      }
      return response;
    } catch (err) {
      return unavailableDetect(err.message);
    }
  });

  ipcMain.handle('nrgb:apply', async (_event, payload) => {
    const fail = (error) => ({
      ok: false,
      appliedChannels: [],
      skippedChannels: [],
      error,
      safeMode: false,
      halted: false,
    });
    if (!payload || typeof payload !== 'object') return fail('Invalid apply request');
    const channels = validChannels(payload.channels);
    if (!channels) return fail('No valid channels selected');
    const effect = validEffect(payload.effect);
    if (!effect) return fail('Invalid effect');
    const color = validColor(payload.color);
    if (!color) return fail('Invalid colour');
    const brightness = clampPercent(payload.brightness);
    const speed = clampPercent(payload.speed);
    if (brightness === null || speed === null) return fail('Invalid brightness/speed');
    const saturation =
      payload.saturation === undefined ? 100 : clampPercent(payload.saturation);
    const illumination =
      payload.illumination === undefined
        ? 50
        : clampPercent(payload.illumination);
    if (saturation === null || illumination === null) {
      return fail('Invalid saturation/illumination');
    }

    const command = {
      cmd: 'apply',
      channels,
      effect,
      color,
      brightness,
      speed,
      saturation,
      illumination,
    };
    try {
      const response = await sendCommand(command);
      if (!response || typeof response !== 'object') return fail('Invalid Neuro Engine response');
      const appliedChannels = filterChannels(response.appliedChannels, channels);
      // ok:true alone is not success: the backend must explicitly
      // confirm at least one requested channel, otherwise this is a
      // failure with a clear error — never a false "Synced".
      const confirmed = response.ok === true && appliedChannels.length > 0;
      const result = {
        ok: confirmed,
        appliedChannels,
        skippedChannels: filterChannels(response.skippedChannels, channels),
        error: confirmed
          ? response.error || null
          : response.error ||
            (response.ok === true
              ? 'Neuro Engine reported success but did not confirm any applied channel'
              : 'Neuro Engine did not confirm the lighting change'),
        safeMode: response.safeMode === true,
        halted: response.halted === true,
      };
      // A manual power-off (effect 'off') is remembered too, so a
      // sleep/resume cycle keeps those lights off instead of
      // resurrecting the effect the user switched off.
      if (result.ok) rememberSuccessfulApply(command, appliedChannels);
      return result;
    } catch (err) {
      return { ...fail(err.message), backendUnavailable: true };
    }
  });

  ipcMain.handle('nrgb:restore', async (_event, payload) => {
    const fail = (error) => ({
      ok: false,
      restoredChannels: [],
      skippedChannels: [],
      error,
    });
    if (!payload || typeof payload !== 'object') return fail('Invalid restore request');
    const channels = validChannels(payload.channels);
    if (!channels) return fail('No valid channels selected');
    try {
      const response = await sendCommand({ cmd: 'restore', channels });
      if (!response || typeof response !== 'object') return fail('Invalid Neuro Engine response');
      // Explicit confirmation only (either spelling): ok:true with
      // no confirmed channel never assumes the requested channels
      // were restored.
      const restoredChannels = Array.isArray(response.restoredChannels)
        ? filterChannels(response.restoredChannels, channels)
        : Array.isArray(response.appliedChannels)
          ? filterChannels(response.appliedChannels, channels)
          : [];
      const confirmed = response.ok === true && restoredChannels.length > 0;
      const result = {
        ok: confirmed,
        restoredChannels,
        skippedChannels: filterChannels(response.skippedChannels, channels),
        error: confirmed
          ? response.error || null
          : response.error ||
            (response.ok === true
              ? 'Neuro Engine reported success but did not confirm any restored channel'
              : 'Neuro Engine did not confirm lighting restoration'),
        safeMode: response.safeMode === true,
        halted: response.halted === true,
      };
      if (result.ok) forgetRestoredChannels(restoredChannels);
      return result;
    } catch (err) {
      return { ...fail(err.message), backendUnavailable: true };
    }
  });

  ipcMain.handle('nrgb:profile-save', (_event, payload) => passThrough('profile-save', payload));
  ipcMain.handle('nrgb:profile-list', (_event, payload) => passThrough('profile-list', payload));
  ipcMain.handle('nrgb:profile-load', (_event, payload) => passThrough('profile-load', payload));
  ipcMain.handle('nrgb:profile-apply', (_event, payload) => passThrough('profile-apply', payload));
  ipcMain.handle('nrgb:profile-delete', (_event, payload) =>
    passThrough('profile-delete', payload),
  );
  ipcMain.handle('nrgb:custom-apply', (_event, payload) => passThrough('custom-apply', payload));
  ipcMain.handle('nrgb:peripheral-apply', (_event, payload) =>
    passThrough('peripheral-apply', payload),
  );
  // Backend protocol 1.1 read-only views + ownership release.
  // Payload-free: passThrough/buildBackendCommand refuse extras by
  // construction (only { cmd } is ever sent for these kinds).
  ipcMain.handle('nrgb:get-capabilities', () => passThrough('getCapabilities'));
  ipcMain.handle('nrgb:get-devices', () => passThrough('getDevices'));
  ipcMain.handle('nrgb:get-effects', () => passThrough('getEffects'));
  ipcMain.handle('nrgb:get-status', () => passThrough('getStatus'));
  ipcMain.handle('nrgb:get-conflicts', () => passThrough('getConflicts'));
  ipcMain.handle('nrgb:release-ownership', () => passThrough('releaseOwnership'));
ipcMain.handle('nrgb:window-control', (_event, action) => {
  if (!mainWindow || mainWindow.isDestroyed()) return { ok: false };
  if (action === 'minimize') mainWindow.minimize();
  else if (action === 'maximize') {
    if (mainWindow.isMaximized()) mainWindow.unmaximize();
    else mainWindow.maximize();
  } else if (action === 'close') mainWindow.close();
  else return { ok: false };
  return { ok: true, maximized: mainWindow.isMaximized() };
});
}

let mainWindow = null;

function createWindow() {
  const startHidden = process.argv.includes('--hidden');
  const win = new BrowserWindow({
    width: 1280,
    height: 800,
    minWidth: 980,
    minHeight: 640,
    backgroundColor: '#0A0F1F',
    autoHideMenuBar: true,
    title: 'N/RGB',
    // Custom purple titlebar: renderer drag strip + renderer box
    // window controls (minimise / maximise / close as neat boxes
    // flush in the top-right corner, per Dawood's design).
    frame: false,
    titleBarStyle: 'hidden',
    icon: path.join(__dirname, '..', 'build', 'icon.ico'),
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      ...ELECTRON_PERF.webPreferences,
    },
  });
  mainWindow = win;
  win.on('closed', () => {
    if (mainWindow === win) mainWindow = null;
  });
  // Hidden/minimised: throttle the renderer to a trickle (the
  // preview animation also pauses itself on visibilitychange);
  // visible again: full rate. Design and behaviour are unchanged.
  const throttle = () => {
    if (!win.isDestroyed()) {
      win.webContents.setFrameRate(ELECTRON_PERF.hiddenFrameRate);
    }
  };
  const unthrottle = () => {
    if (!win.isDestroyed()) {
      win.webContents.setFrameRate(ELECTRON_PERF.visibleFrameRate);
    }
  };
  const sendState = () => {
    if (!win.isDestroyed()) win.webContents.send('nrgb:window-state', { maximized: win.isMaximized() });
  };
  win.on('maximize', sendState);
  win.on('unmaximize', sendState);
  win.on('minimize', throttle);
  win.on('hide', throttle);
  win.on('restore', unthrottle);
  win.on('show', unthrottle);
  win.on('focus', unthrottle);
  win.webContents.setBackgroundThrottling(true);
  win.loadURL('app://-/index.html');
  // Launched at Windows startup: come up minimised, not in the way.
  if (startHidden) win.minimize();
  win.webContents.setWindowOpenHandler(({ url }) => {
    if (isSafeExternalUrl(url)) shell.openExternal(url);
    return { action: 'deny' };
  });
  win.webContents.on('will-navigate', (event, url) => {
    if (!url.startsWith('app://')) event.preventDefault();
  });
}

app.on('second-instance', () => {
  if (mainWindow && !mainWindow.isDestroyed()) {
    if (mainWindow.isMinimized()) mainWindow.restore();
    mainWindow.show();
    mainWindow.focus();
  }
});

app.whenReady().then(() => {
  if (!gotSingleInstanceLock) return;
  loadSettings();
  // Keep the OS login item in step with the saved setting (it may have
  // been removed outside the app). Failure is logged, not fatal.
  try {
    if (app.isPackaged) applyLoginItem(currentSettings.startup);
  } catch (err) {
    console.error('[nrgb] could not sync login item:', err.message);
  }
  registerAppProtocol();
  registerIpc();
  registerPowerEvents();
  createWindow();
  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});
app.on('window-all-closed', () => {
  stopBackend();
  if (process.platform !== 'darwin') app.quit();
});
app.on('before-quit', stopBackend);
