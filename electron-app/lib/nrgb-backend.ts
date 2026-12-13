/**
 * Renderer-side bridge to the Electron main process, which owns the
 * nrgb-backend.exe child process (line-JSON over stdin/stdout).
 * In a plain browser (no preload bridge) every call resolves to an honest
 * "backend unavailable" result instead of throwing or faking hardware.
 */

export const APP_VERSION = '1.0.0';

export type HeaderInfo = {
  key: string;
  label: string;
  configuredLeds: number | null;
  maxLeds: number | null;
  /** True only when the backend explicitly verified a write path. */
  controllable: boolean;
  status: string;
};

export type RamInfo = {
  locator: string;
  manufacturer: string;
  partNumber: string;
  capacityMb: number | null;
  brand: string;
  status: string;
  rgbCapable: boolean;
};

export type PeripheralInfo = {
  name: string;
  category: string;
  present: boolean;
  status: string;
};

export type MotherboardInfo = {
  present: boolean;
  model: string | null;
  status: string;
  onboardLeds: number;
  /** As reported by the backend; null when it does not send them. */
  manufacturer: string | null;
  vendor: string | null;
  /** 12V RGB (non-addressable) headers — detected only, never driven. */
  rgb12vHeaders: number;
  rgb12vStatus: string | null;
};

export type VendorInfo = {
  name: string;
  status: string;
};

export type RamBrandInfo = {
  brand: string;
  status: string;
};

export type DetectResult = {
  ok: boolean;
  version: string;
  controllerPresent: boolean;
  probeOk: boolean;
  firmware: string | null;
  argbChannels: number;
  /** Explicit backend authorization; detection alone never grants control. */
  controllableChannels: string[];
  headers: HeaderInfo[];
  motherboard: MotherboardInfo;
  ram: RamInfo[];
  peripherals: PeripheralInfo[];
  /** Motherboard vendors the backend knows about; [] when not sent. */
  vendors: VendorInfo[];
  /** RAM brands the backend knows about; [] when not sent. */
  ramBrands: RamBrandInfo[];
  conflict: { safeMode: boolean; vendorApp: string | null; message: string | null };
  statusMessage: string | null;
  effects: string[];
  backendUnavailable?: boolean;
  error?: string | null;
};

export type NrgbSettings = {
  startup: boolean;
  restore: boolean;
  sleep: boolean;
  lowcpu: boolean;
};

export const DEFAULT_SETTINGS: NrgbSettings = {
  startup: false,
  restore: false,
  sleep: false,
  lowcpu: false,
};

export type SettingsResult = {
  ok: boolean;
  settings: NrgbSettings;
  error: string | null;
  backendUnavailable?: boolean;
};

export type ProfilePayload = {
  name: string;
  channels: string[];
  effect?: string;
  color?: string;
  colors?: string[];
  brightness: number;
  speed?: number;
};

export type SavedProfile = {
  name: string;
  channels: string[];
  effect: string | null;
  color: string | null;
  colors: string[];
  brightness: number | null;
  speed: number | null;
};

export type ProfileResult = {
  ok: boolean;
  error: string | null;
  backendUnavailable?: boolean;
};

export type ProfileListResult = ProfileResult & { profiles: string[] };
export type ProfileLoadResult = ProfileResult & { profile: SavedProfile | null };
export type ProfileApplyResult = ProfileResult & {
  appliedChannels: string[];
  skippedChannels: string[];
  profile: SavedProfile | null;
};

export type CustomApplyPayload = {
  channels: string[];
  colors: string[];
  brightness: number;
  speed?: number;
};

export type CustomApplyResult = ProfileResult & {
  appliedChannels: string[];
  skippedChannels: string[];
};

export type ApplyPayload = {
  channels: string[];
  effect: string;
  color: string;
  brightness: number;
  speed: number;
};

export type ApplyResult = {
  ok: boolean;
  appliedChannels: string[];
  skippedChannels: string[];
  error: string | null;
  safeMode: boolean;
  halted: boolean;
  backendUnavailable?: boolean;
};

export type RestoreResult = {
  ok: boolean;
  restoredChannels: string[];
  skippedChannels: string[];
  error: string | null;
  safeMode?: boolean;
  halted?: boolean;
  backendUnavailable?: boolean;
};

type NrgbBridge = {
  detect: () => Promise<unknown>;
  apply: (payload: ApplyPayload) => Promise<unknown>;
  restore: (payload: { channels: string[] }) => Promise<unknown>;
  getSettings?: () => Promise<unknown>;
  setSettings?: (payload: Partial<NrgbSettings>) => Promise<unknown>;
  profileSave?: (payload: ProfilePayload) => Promise<unknown>;
  profileList?: () => Promise<unknown>;
  profileLoad?: (payload: { name: string }) => Promise<unknown>;
  profileApply?: (payload: { name: string }) => Promise<unknown>;
  profileDelete?: (payload: { name: string }) => Promise<unknown>;
  customApply?: (payload: CustomApplyPayload) => Promise<unknown>;
};

declare global {
  interface Window {
    nrgb?: NrgbBridge;
  }
}

function bridge(): NrgbBridge | null {
  if (typeof window === 'undefined') return null;
  return window.nrgb ?? null;
}

export function unavailableDetect(error: string): DetectResult {
  return {
    ok: false,
    version: APP_VERSION,
    controllerPresent: false,
    probeOk: false,
    firmware: null,
    argbChannels: 0,
    controllableChannels: [],
    headers: [],
    motherboard: {
      present: false,
      model: null,
      status: 'not-detected',
      onboardLeds: 0,
      manufacturer: null,
      vendor: null,
      rgb12vHeaders: 0,
      rgb12vStatus: null,
    },
    ram: [],
    peripherals: [],
    vendors: [],
    ramBrands: [],
    conflict: { safeMode: false, vendorApp: null, message: null },
    statusMessage: 'Controller not detected — backend unavailable.',
    effects: [],
    backendUnavailable: true,
    error,
  };
}

function asRecord(value: unknown): Record<string, unknown> {
  return value && typeof value === 'object' ? (value as Record<string, unknown>) : {};
}

function asString(value: unknown): string | null {
  return typeof value === 'string' && value.trim() !== '' ? value : null;
}

function asNumber(value: unknown): number | null {
  return typeof value === 'number' && Number.isFinite(value) ? value : null;
}

function asStringArray(value: unknown): string[] {
  return Array.isArray(value)
    ? value.filter((entry): entry is string => typeof entry === 'string')
    : [];
}

/**
 * Vendor / RAM-brand lists arrive as strings or objects depending on
 * backend version; normalize both, drop nameless entries, and never
 * invent a status the backend did not report.
 */
function normalizeNamedStatuses(
  value: unknown,
  nameKeys: string[],
): { name: string; status: string }[] {
  if (!Array.isArray(value)) return [];
  const entries: { name: string; status: string }[] = [];
  for (const entry of value) {
    if (typeof entry === 'string') {
      if (entry.trim() !== '') entries.push({ name: entry, status: 'detected-only' });
      continue;
    }
    const record = asRecord(entry);
    const name = nameKeys.map((key) => asString(record[key])).find(Boolean) ?? null;
    if (!name) continue;
    entries.push({ name, status: asString(record.status) ?? 'detected-only' });
  }
  return entries;
}

function normalizeSettings(raw: unknown): NrgbSettings {
  const data = asRecord(raw);
  return {
    startup: data.startup === true,
    restore: data.restore === true,
    sleep: data.sleep === true,
    lowcpu: data.lowcpu === true,
  };
}

function normalizeProfile(raw: unknown, fallbackName: string): SavedProfile | null {
  const data = asRecord(raw);
  if (Object.keys(data).length === 0) return null;
  return {
    name: asString(data.name) ?? fallbackName,
    channels: asStringArray(data.channels),
    effect: asString(data.effect),
    color: asString(data.color),
    colors: asStringArray(data.colors),
    brightness: asNumber(data.brightness),
    speed: asNumber(data.speed),
  };
}

/** Fill every field with a safe default so the UI never trusts raw IPC data. */
export function normalizeDetect(raw: unknown): DetectResult {
  const data = asRecord(raw);
  const motherboard = asRecord(data.motherboard);
  const conflict = asRecord(data.conflict);
  const headers = Array.isArray(data.headers)
    ? data.headers
        .map((entry) => {
          const header = asRecord(entry);
          const key = asString(header.key);
          if (!key) return null;
          return {
            key,
            label: asString(header.label) ?? key,
            configuredLeds: asNumber(header.configuredLeds),
            maxLeds: asNumber(header.maxLeds),
            controllable: header.controllable === true,
            status: asString(header.status) ?? 'unknown',
          } satisfies HeaderInfo;
        })
        .filter((header): header is HeaderInfo => header !== null)
    : [];
  const ram = Array.isArray(data.ram)
    ? data.ram.map((entry) => {
        const module = asRecord(entry);
        return {
          locator: asString(module.locator) ?? '',
          manufacturer: asString(module.manufacturer) ?? '',
          partNumber: asString(module.partNumber) ?? '',
          capacityMb: asNumber(module.capacityMb),
          brand: asString(module.brand) ?? '',
          status: asString(module.status) ?? 'unknown',
          rgbCapable: module.rgbCapable === true,
        } satisfies RamInfo;
      })
    : [];
  const peripherals = Array.isArray(data.peripherals)
    ? data.peripherals.map((entry) => {
        const peripheral = asRecord(entry);
        return {
          name: asString(peripheral.name) ?? 'Peripheral',
          category: asString(peripheral.category) ?? '',
          present: peripheral.present === true,
          status: asString(peripheral.status) ?? 'unknown',
        } satisfies PeripheralInfo;
      })
    : [];

  return {
    ok: data.ok === true,
    version: asString(data.version) ?? APP_VERSION,
    controllerPresent: data.controllerPresent === true,
    probeOk: data.probeOk === true,
    firmware: asString(data.firmware),
    argbChannels: asNumber(data.argbChannels) ?? headers.length,
    controllableChannels: Array.from(new Set(asStringArray(data.controllableChannels))),
    headers,
    motherboard: {
      present: motherboard.present === true,
      model: asString(motherboard.model),
      status: asString(motherboard.status) ?? 'unknown',
      onboardLeds: asNumber(motherboard.onboardLeds) ?? 0,
      manufacturer: asString(motherboard.manufacturer),
      vendor: asString(motherboard.vendor) ?? asString(motherboard.manufacturer),
      rgb12vHeaders: Math.max(0, Math.round(asNumber(motherboard.rgb12vHeaders) ?? 0)),
      rgb12vStatus: asString(motherboard.rgb12vStatus),
    },
    ram,
    peripherals,
    vendors: normalizeNamedStatuses(data.vendors, ['name', 'vendor', 'brand']),
    ramBrands: normalizeNamedStatuses(data.ramBrands, ['brand', 'name', 'vendor']).map(
      (entry) => ({ brand: entry.name, status: entry.status }),
    ),
    conflict: {
      safeMode: conflict.safeMode === true,
      vendorApp: asString(conflict.vendorApp),
      message: asString(conflict.message),
    },
    statusMessage: asString(data.statusMessage),
    effects: Array.isArray(data.effects)
      ? data.effects.filter((effect): effect is string => typeof effect === 'string')
      : [],
    backendUnavailable: data.backendUnavailable === true,
    error: asString(data.error),
  };
}

export async function detectBackend(): Promise<DetectResult> {
  const api = bridge();
  if (!api) return unavailableDetect('Backend unavailable outside the desktop app');
  try {
    return normalizeDetect(await api.detect());
  } catch (err) {
    return unavailableDetect(err instanceof Error ? err.message : 'Backend unavailable');
  }
}

export async function applyBackend(payload: ApplyPayload): Promise<ApplyResult> {
  const api = bridge();
  if (!api) {
    return {
      ok: false,
      appliedChannels: [],
      skippedChannels: [],
      error: 'Backend unavailable outside the desktop app',
      safeMode: false,
      halted: false,
      backendUnavailable: true,
    };
  }
  try {
    const data = asRecord(await api.apply(payload));
    const appliedChannels = Array.from(
      new Set(asStringArray(data.appliedChannels).filter((c) => payload.channels.includes(c))),
    );
    // Defence in depth with the main process: ok:true with no
    // confirmed requested channel is a failure, never "Synced".
    const confirmed = data.ok === true && appliedChannels.length > 0;
    return {
      ok: confirmed,
      appliedChannels,
      skippedChannels: Array.isArray(data.skippedChannels)
        ? data.skippedChannels.filter((c): c is string => typeof c === 'string')
        : [],
      error:
        asString(data.error) ??
        (confirmed
          ? null
          : data.ok === true
            ? 'Backend reported success but did not confirm any applied channel'
            : 'Backend did not confirm the lighting change'),
      safeMode: data.safeMode === true,
      halted: data.halted === true,
      backendUnavailable: data.backendUnavailable === true,
    };
  } catch (err) {
    return {
      ok: false,
      appliedChannels: [],
      skippedChannels: [],
      error: err instanceof Error ? err.message : 'Apply failed',
      safeMode: false,
      halted: false,
      backendUnavailable: true,
    };
  }
}

export async function restoreBackend(channels: string[]): Promise<RestoreResult> {
  const api = bridge();
  if (!api) {
    return {
      ok: false,
      restoredChannels: [],
      skippedChannels: [],
      error: 'Backend unavailable outside the desktop app',
      backendUnavailable: true,
    };
  }
  try {
    const data = asRecord(await api.restore({ channels }));
    // The backend answers restore with appliedChannels (the
    // channels it actually wrote); accept either spelling, but an
    // explicit non-empty confirmation is required either way.
    const restoredChannels = Array.from(
      new Set(
        asStringArray(
          Array.isArray(data.restoredChannels) ? data.restoredChannels : data.appliedChannels,
        ).filter((c) => channels.includes(c)),
      ),
    );
    const confirmed = data.ok === true && restoredChannels.length > 0;
    return {
      ok: confirmed,
      restoredChannels,
      skippedChannels: Array.isArray(data.skippedChannels)
        ? data.skippedChannels.filter((c): c is string => typeof c === 'string')
        : [],
      error:
        asString(data.error) ??
        (confirmed
          ? null
          : data.ok === true
            ? 'Backend reported success but did not confirm any restored channel'
            : 'Backend did not confirm lighting restoration'),
      safeMode: data.safeMode === true,
      halted: data.halted === true,
      backendUnavailable: data.backendUnavailable === true,
    };
  } catch (err) {
    return {
      ok: false,
      restoredChannels: [],
      skippedChannels: [],
      error: err instanceof Error ? err.message : 'Restore failed',
      backendUnavailable: true,
    };
  }
}

const UNAVAILABLE = 'Backend unavailable outside the desktop app';

export async function getSettingsBackend(): Promise<SettingsResult> {
  const api = bridge();
  if (!api?.getSettings) {
    return { ok: false, settings: { ...DEFAULT_SETTINGS }, error: UNAVAILABLE, backendUnavailable: true };
  }
  try {
    const data = asRecord(await api.getSettings());
    return {
      ok: data.ok === true,
      settings: normalizeSettings(data.settings),
      error: asString(data.error),
      backendUnavailable: data.backendUnavailable === true,
    };
  } catch (err) {
    return {
      ok: false,
      settings: { ...DEFAULT_SETTINGS },
      error: err instanceof Error ? err.message : 'Could not load settings',
      backendUnavailable: true,
    };
  }
}

export async function setSettingsBackend(
  patch: Partial<NrgbSettings>,
): Promise<SettingsResult> {
  const api = bridge();
  if (!api?.setSettings) {
    return { ok: false, settings: { ...DEFAULT_SETTINGS }, error: UNAVAILABLE, backendUnavailable: true };
  }
  try {
    const data = asRecord(await api.setSettings(patch));
    return {
      ok: data.ok === true,
      settings: normalizeSettings(data.settings),
      error: asString(data.error) ?? (data.ok === true ? null : 'Could not save settings'),
      backendUnavailable: data.backendUnavailable === true,
    };
  } catch (err) {
    return {
      ok: false,
      settings: { ...DEFAULT_SETTINGS },
      error: err instanceof Error ? err.message : 'Could not save settings',
      backendUnavailable: true,
    };
  }
}

async function profileCall(
  call: ((payload: never) => Promise<unknown>) | undefined,
  payload: unknown,
  failure: string,
): Promise<Record<string, unknown>> {
  if (!call) {
    return { ok: false, error: UNAVAILABLE, backendUnavailable: true };
  }
  try {
    return asRecord(await call(payload as never));
  } catch (err) {
    return {
      ok: false,
      error: err instanceof Error ? err.message : failure,
      backendUnavailable: true,
    };
  }
}

function profileResult(data: Record<string, unknown>, failure: string): ProfileResult {
  return {
    ok: data.ok === true,
    error: asString(data.error) ?? (data.ok === true ? null : failure),
    backendUnavailable: data.backendUnavailable === true,
  };
}

export async function profileSaveBackend(payload: ProfilePayload): Promise<ProfileResult> {
  const data = await profileCall(bridge()?.profileSave, payload, 'Could not save profile');
  return profileResult(data, 'Could not save profile');
}

export async function profileListBackend(): Promise<ProfileListResult> {
  const api = bridge();
  if (!api?.profileList) {
    return { ok: false, profiles: [], error: UNAVAILABLE, backendUnavailable: true };
  }
  try {
    const data = asRecord(await api.profileList());
    const raw = Array.isArray(data.profiles) ? data.profiles : [];
    const profiles = raw
      .map((entry) =>
        typeof entry === 'string' ? entry : asString(asRecord(entry).name),
      )
      .filter((name): name is string => Boolean(name));
    return { ...profileResult(data, 'Could not list profiles'), profiles };
  } catch (err) {
    return {
      ok: false,
      profiles: [],
      error: err instanceof Error ? err.message : 'Could not list profiles',
      backendUnavailable: true,
    };
  }
}

export async function profileLoadBackend(name: string): Promise<ProfileLoadResult> {
  const data = await profileCall(bridge()?.profileLoad, { name }, 'Could not load profile');
  return {
    ...profileResult(data, 'Could not load profile'),
    profile: data.ok === true ? normalizeProfile(data.profile, name) : null,
  };
}

export async function profileApplyBackend(name: string): Promise<ProfileApplyResult> {
  const data = await profileCall(bridge()?.profileApply, { name }, 'Could not apply profile');
  const appliedChannels = Array.from(new Set(asStringArray(data.appliedChannels)));
  const base = profileResult(data, 'Could not apply profile');
  return {
    ...base,
    ok: base.ok && appliedChannels.length > 0,
    error:
      base.error ??
      (base.ok && appliedChannels.length === 0
        ? 'Backend reported success but did not confirm any applied channel'
        : null),
    appliedChannels,
    skippedChannels: asStringArray(data.skippedChannels),
    profile: normalizeProfile(data.profile, name),
  };
}

export async function profileDeleteBackend(name: string): Promise<ProfileResult> {
  const data = await profileCall(bridge()?.profileDelete, { name }, 'Could not delete profile');
  return profileResult(data, 'Could not delete profile');
}

export async function customApplyBackend(
  payload: CustomApplyPayload,
): Promise<CustomApplyResult> {
  const data = await profileCall(bridge()?.customApply, payload, 'Custom apply failed');
  const appliedChannels = Array.from(
    new Set(asStringArray(data.appliedChannels).filter((c) => payload.channels.includes(c))),
  );
  const base = profileResult(data, 'Custom apply failed');
  return {
    ...base,
    ok: base.ok && appliedChannels.length > 0,
    error:
      base.error ??
      (base.ok && appliedChannels.length === 0
        ? 'Backend reported success but did not confirm any applied channel'
        : null),
    appliedChannels,
    skippedChannels: asStringArray(data.skippedChannels),
  };
}
