import {
  Cable,
  Cpu,
  Fan,
  Headphones,
  House,
  Info,
  Keyboard,
  Mouse,
  MemoryStick,
  Palette,
  RectangleHorizontal,
  RefreshCw,
  Settings,
  ShieldCheck,
  type LucideIcon,
} from 'lucide-react';
import type {
  AdapterInfo,
  ApplyPayload,
  BoardProfileInfo,
  CustomApplyPayload,
  DetectResult,
} from './nrgb-backend';

export type NavId = 'home' | 'sync' | 'studio' | 'compat' | 'settings' | 'about';

export const NAV_ITEMS: { id: NavId; label: string; icon: LucideIcon }[] = [
  { id: 'home', label: 'Home', icon: House },
  { id: 'sync', label: 'Sync Center', icon: RefreshCw },
  { id: 'studio', label: 'Lighting Studio', icon: Palette },
  { id: 'compat', label: 'Compatibility', icon: ShieldCheck },
  { id: 'settings', label: 'Settings', icon: Settings },
  { id: 'about', label: 'About', icon: Info },
];

export const PAGE_COPY: Record<NavId, { title: string; subtitle: string }> = {
  home: { title: 'Dashboard', subtitle: 'Overview of every connected lighting device.' },
  sync: { title: 'Sync Center', subtitle: 'Choose which devices follow the master effect.' },
  studio: { title: 'Lighting Studio', subtitle: 'Craft effects and push them to your rig.' },
  compat: { title: 'Compatibility', subtitle: 'Hardware support detected on this system.' },
  settings: { title: 'Settings', subtitle: 'Startup, power and performance preferences.' },
  about: { title: 'About', subtitle: 'Version and build information.' },
};

// ---------------------------------------------------------------------------
// Effects: the four design effects, mapped onto whatever names the backend
// reports. A design effect the backend does not offer stays visible but
// disabled — it is never sent to hardware under a guessed name.
// ---------------------------------------------------------------------------

export const EFFECTS = [
  { id: 'rainbow', label: 'Rainbow Wave' },
  { id: 'static', label: 'Static' },
  { id: 'breathing', label: 'Breathing' },
  { id: 'cycle', label: 'Spectrum Cycle' },
  { id: 'wave', label: 'Wave' },
  { id: 'comet', label: 'Comet' },
  { id: 'gradient', label: 'Gradient' },
  { id: 'custom-rainbow', label: 'Custom Rainbow' },
  { id: 'multi-colour', label: 'Multi-colour' },
] as const;

export type EffectId = (typeof EFFECTS)[number]['id'];

const EFFECT_BACKEND_CANDIDATES: Record<EffectId, string[]> = {
  rainbow: ['rainbow', 'rainbow-wave'],
  static: ['static', 'solid', 'fixed'],
  breathing: ['breathing', 'breath', 'pulse', 'fade'],
  cycle: ['spectrum-cycle', 'cycle', 'spectrum', 'color-cycle', 'colour-cycle'],
  wave: ['wave'],
  comet: ['comet'],
  gradient: ['gradient'],
  'custom-rainbow': ['custom-rainbow'],
  'multi-colour': ['multi-colour', 'multi-color'],
};

function normalizeEffectName(name: string): string {
  return name.trim().toLowerCase().replace(/[\s_]+/g, '-');
}

/**
 * Backend name for a design effect, or null when the backend reported an
 * effect list that does not include it. With no reported list (backend
 * unavailable) the design id itself is used — apply then fails honestly
 * at the backend instead of pretending to work.
 */
export function backendEffectName(effect: EffectId, backendEffects: string[]): string | null {
  if (backendEffects.length === 0) return effect;
  const candidates = EFFECT_BACKEND_CANDIDATES[effect];
  const match = backendEffects.find((name) =>
    candidates.includes(normalizeEffectName(name)),
  );
  return match ?? null;
}

export function availableEffectIds(backendEffects: string[]): EffectId[] {
  return EFFECTS.map((effect) => effect.id).filter(
    (id) => backendEffectName(id, backendEffects) !== null,
  );
}

// Calibrated swatches (v1.1.0), identical to the backend renderer's
// list in streaming.cpp — LED strips render raw RGB too saturated /
// shifted, so orange/yellow/green/cyan/blue/purple/pink are pulled
// to the colour they should read as. Purple is a real purple
// (#a020f0, hue ~276), not the old electric violet #8b00ff.
export const SWATCHES = [
  { name: 'Red', value: '#ff0000' },
  { name: 'Orange', value: '#ff7a00' },
  { name: 'Yellow', value: '#ffd400' },
  { name: 'Green', value: '#00e65c' },
  { name: 'Cyan', value: '#00e5ff' },
  { name: 'Blue', value: '#0057ff' },
  { name: 'Purple', value: '#a020f0' },
  { name: 'Pink', value: '#ff4fa3' },
];

export type StudioMode = 'effect' | 'custom';

export type LightingState = {
  enabled: boolean;
  effect: EffectId;
  color: string;
  brightness: number;
  speed: number;
  /** Lighting Studio: preset effect or a user-built gradient. */
  studioMode: StudioMode;
  /** Custom gradient stops, 2-8 hex colours. */
  gradientStops: string[];
  /** 0-100; 100 keeps the picked colour's saturation. */
  saturation: number;
  /** 0-100; 50 is neutral, higher lifts lightness, lower deepens it. */
  illumination: number;
};

// Identity defaults (v1.1.0): brightness 100, speed 50,
// saturation 100, illumination 50. The old brightness-80 default
// froze Rainbow/Spectrum in the backend's dimmed static frame.
export const INITIAL_LIGHTING: LightingState = {
  enabled: true,
  effect: 'rainbow',
  color: '#a020f0',
  brightness: 100,
  speed: 50,
  studioMode: 'effect',
  gradientStops: ['#a020f0', '#00e5ff'],
  saturation: 100,
  illumination: 50,
};

export const GRADIENT_PRESETS: { name: string; stops: string[] }[] = [
  { name: 'Purple Haze', stops: ['#a020f0', '#ff4fa3'] },
  { name: 'Ocean', stops: ['#0057ff', '#00e5ff'] },
  { name: 'Sunset', stops: ['#ff0000', '#ff7a00', '#ffd400'] },
  { name: 'Forest', stops: ['#00e65c', '#00e5ff'] },
];

// ---------------------------------------------------------------------------
// Colour transform (Lighting Studio saturation / illumination). A real
// HSL transform applied to the colour(s) that go into the apply
// payload — never a dummy slider. saturation 100 + illumination 50 is
// the identity; saturation 0 is grey; illumination moves lightness.
// ---------------------------------------------------------------------------

function hexToHsl(hex: string): { h: number; s: number; l: number } | null {
  const match = /^#([0-9a-fA-F]{6})$/.exec(hex.trim());
  if (!match) return null;
  const value = parseInt(match[1], 16);
  const r = ((value >> 16) & 255) / 255;
  const g = ((value >> 8) & 255) / 255;
  const b = (value & 255) / 255;
  const max = Math.max(r, g, b);
  const min = Math.min(r, g, b);
  const l = (max + min) / 2;
  if (max === min) return { h: 0, s: 0, l };
  const delta = max - min;
  const sat = l > 0.5 ? delta / (2 - max - min) : delta / (max + min);
  let h: number;
  if (max === r) h = ((g - b) / delta + (g < b ? 6 : 0)) * 60;
  else if (max === g) h = ((b - r) / delta + 2) * 60;
  else h = ((r - g) / delta + 4) * 60;
  return { h, s: sat, l };
}

function hslToHex(h: number, s: number, l: number): string {
  const hue = ((h % 360) + 360) % 360;
  const sat = Math.min(1, Math.max(0, s));
  const light = Math.min(1, Math.max(0, l));
  const chroma = (1 - Math.abs(2 * light - 1)) * sat;
  const x = chroma * (1 - Math.abs(((hue / 60) % 2) - 1));
  const m = light - chroma / 2;
  let rgb: [number, number, number];
  if (hue < 60) rgb = [chroma, x, 0];
  else if (hue < 120) rgb = [x, chroma, 0];
  else if (hue < 180) rgb = [0, chroma, x];
  else if (hue < 240) rgb = [0, x, chroma];
  else if (hue < 300) rgb = [x, 0, chroma];
  else rgb = [chroma, 0, x];
  const channel = (v: number) =>
    Math.round((v + m) * 255)
      .toString(16)
      .padStart(2, '0');
  return `#${channel(rgb[0])}${channel(rgb[1])}${channel(rgb[2])}`;
}

export function adjustColour(
  hex: string,
  saturation: number,
  illumination: number,
): string {
  const hsl = hexToHsl(hex);
  if (!hsl) return hex;
  const satScale = Math.min(100, Math.max(0, saturation)) / 100;
  // Piecewise illumination, identical to the backend renderer:
  // 50 = the colour itself; below 50 lightness scales down toward
  // black (deeper); above 50 it moves toward white (lighter).
  // Monotonic over the whole range, no dead zone.
  const illum = Math.min(100, Math.max(0, illumination));
  const lightness =
    illum <= 50
      ? hsl.l * (illum / 50)
      : hsl.l + (1 - hsl.l) * ((illum - 50) / 50);
  return hslToHex(hsl.h, hsl.s * satScale, lightness);
}

/** Preview colour: raw pick + saturation/illumination. Payloads send
 * the raw pick plus saturation/illumination; backend transforms once. */
export function effectiveColour(lighting: LightingState): string {
  return adjustColour(lighting.color, lighting.saturation, lighting.illumination);
}

/** Preview gradient stops (2-8, transformed); payloads send raw stops. */
export function effectiveGradientStops(lighting: LightingState): string[] {
  return lighting.gradientStops
    .slice(0, 8)
    .map((stop) => adjustColour(stop, lighting.saturation, lighting.illumination));
}

/** Effects whose output actually uses the picked colour. */
export function effectUsesColour(effect: EffectId): boolean {
  return effect === 'static' || effect === 'breathing' || effect === 'comet';
}

/** Effects driven by the user gradient stops, not one colour. */
export function effectUsesGradient(effect: EffectId): boolean {
  return (
    effect === 'custom-rainbow' ||
    effect === 'multi-colour' ||
    effect === 'gradient'
  );
}

/** Animated effects: speed really changes the streamed output. */
export function effectIsAnimated(effect: EffectId): boolean {
  return effect !== 'static';
}

export type EffectControls = {
  showSwatches: boolean;
  showGradient: boolean;
  showSpeed: boolean;
  showSaturationIllumination: boolean;
};

/**
 * Which controls a studio state honestly offers. Rainbow / Spectrum
 * Cycle / Wave generate their own colours (no swatches — picking one
 * used to tint nothing and confuse); Static has no speed; Custom
 * Rainbow / Multi-colour use the gradient editor; the Custom
 * gradient tab is a static gradient, so no speed there either.
 * Saturation/illumination apply to every effect the studio offers
 * (streamed multi-colour included), so they always show.
 */
export function effectControls(
  effect: EffectId,
  studioMode: StudioMode,
): EffectControls {
  if (studioMode === 'custom') {
    return {
      showSwatches: false,
      showGradient: true,
      showSpeed: false,
      showSaturationIllumination: true,
    };
  }
  return {
    showSwatches: effectUsesColour(effect),
    showGradient: effectUsesGradient(effect),
    showSpeed: effectIsAnimated(effect),
    showSaturationIllumination: true,
  };
}

export function effectLabel(lighting: LightingState): string {
  if (lighting.studioMode === 'custom') return 'Custom gradient';
  return EFFECTS.find((effect) => effect.id === lighting.effect)?.label ?? '';
}

/** Snapshot of what the hardware was last confirmed to show. */
export type AppliedSnapshot = {
  lighting: LightingState;
  channels: string[];
};

/**
 * True when the draft lighting still describes the applied snapshot
 * (only the fields that drive the lit output count, mirroring
 * patchChangesAppliedLighting). Drives the preview caption's
 * Preview/Synced truth and the header unselect restore union.
 */
export function lightingMatchesSnapshot(
  draft: LightingState,
  snapshot: AppliedSnapshot | null,
): boolean {
  if (!snapshot || !draft.enabled) return false;
  const applied = snapshot.lighting;
  if (draft.studioMode !== applied.studioMode) return false;
  if (draft.brightness !== applied.brightness) return false;
  if (
    draft.saturation !== applied.saturation ||
    draft.illumination !== applied.illumination
  ) {
    return false;
  }
  if (draft.studioMode === 'custom') {
    return (
      draft.gradientStops.length === applied.gradientStops.length &&
      draft.gradientStops.every((stop, i) => stop === applied.gradientStops[i])
    );
  }
  if (draft.effect !== applied.effect) return false;
  if (effectUsesColour(draft.effect) && draft.color !== applied.color) return false;
  if (effectUsesGradient(draft.effect)) {
    if (
      draft.gradientStops.length !== applied.gradientStops.length ||
      draft.gradientStops.some((stop, i) => stop !== applied.gradientStops[i])
    ) {
      return false;
    }
  }
  if (effectIsAnimated(draft.effect) && draft.speed !== applied.speed) return false;
  return true;
}

/**
 * Channels a deselect must hand back: the union of the applied list
 * and the snapshot's channels, intersected with what is being
 * deselected — a channel the snapshot lit must be restored even if
 * a settings change already cleared its "Synced" label.
 */
export function deselectRestoreChannels(
  deselected: string[],
  applied: string[],
  snapshot: AppliedSnapshot | null,
): string[] {
  const lit = new Set([...applied, ...(snapshot?.channels ?? [])]);
  return deselected.filter((channel) => lit.has(channel));
}

/**
 * True when a lighting patch changes what the hardware is currently
 * showing, so a previous "Synced" no longer describes it. Picking a
 * colour while Rainbow runs (or moving Speed while Static runs) only
 * stores a preference for later — the lit channels still match the
 * visible effect, so their synced state must survive. A patch that
 * changes nothing (same swatch, same slider value) never counts.
 */
export function patchChangesAppliedLighting(
  current: LightingState,
  patch: Partial<LightingState>,
): boolean {
  if (patch.studioMode !== undefined && patch.studioMode !== current.studioMode) {
    return true;
  }
  const gradientDriven =
    current.studioMode === 'custom' || effectUsesGradient(current.effect);
  if (
    patch.gradientStops !== undefined &&
    gradientDriven &&
    (patch.gradientStops.length !== current.gradientStops.length ||
      patch.gradientStops.some((stop, i) => stop !== current.gradientStops[i]))
  ) {
    return true;
  }
  // Saturation/illumination now reach the backend for every effect
  // (streamed multi-colour included), so they always desync.
  if (
    (patch.saturation !== undefined && patch.saturation !== current.saturation) ||
    (patch.illumination !== undefined &&
      patch.illumination !== current.illumination)
  ) {
    return true;
  }
  if (patch.effect !== undefined && patch.effect !== current.effect) return true;
  if (patch.brightness !== undefined && patch.brightness !== current.brightness) {
    return true;
  }
  if (
    patch.color !== undefined &&
    patch.color !== current.color &&
    current.studioMode === 'effect' &&
    effectUsesColour(current.effect)
  ) {
    return true;
  }
  // Speed is real for animated effects (streamed phase rate) and
  // meaningless for Static / the static Custom gradient.
  if (
    patch.speed !== undefined &&
    patch.speed !== current.speed &&
    current.studioMode === 'effect' &&
    effectIsAnimated(current.effect)
  ) {
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
// Master power toggle. OFF is a real lights-off apply — effect 'off'
// (a backend effect, also used by the sleep path in the main process)
// with black at brightness 0 — never a restore: restore hands channels
// back to their previous/firmware lighting, which on real hardware is
// the rainbow the user just asked to turn off. ON re-applies the last
// backend-confirmed payload; the off payload never replaces it.
// ---------------------------------------------------------------------------

/**
 * Channels the master OFF must actually switch off: everything
 * selected, plus anything the last confirmed apply lit (even if a
 * later settings change cleared its "Synced" label), limited to
 * channels the backend can control. When nothing is selected or was
 * ever applied the firmware lighting is still burning, so OFF means
 * every controllable channel — an empty target would leave it lit.
 */
export function powerOffChannels(
  selected: string[],
  applied: string[],
  lastAppliedChannels: string[],
  controllableChannels: string[],
): string[] {
  const wanted = new Set([...selected, ...applied, ...lastAppliedChannels]);
  const targets = controllableChannels.filter((channel) => wanted.has(channel));
  return targets.length > 0 ? targets : [...controllableChannels];
}

export function buildPowerOffPayload(channels: string[]): ApplyPayload {
  return {
    channels: [...channels],
    effect: 'off',
    color: '#000000',
    brightness: 0,
    speed: 0,
    saturation: 100,
    illumination: 50,
  };
}

/**
 * The last payload the Neuro Engine confirmed, preset or custom, so
 * master ON can put exactly that back (custom gradients included).
 */
export type LastApplied =
  | { kind: 'effect'; payload: ApplyPayload }
  | { kind: 'custom'; payload: CustomApplyPayload };

export type PowerOnAction = LastApplied;

/**
 * Payload for master ON, or null when there is nothing honest to
 * re-apply (no controllable channel, or the current effect is not
 * offered by the backend and no confirmed payload exists) — the
 * switch then simply enables and a manual Apply stays possible.
 * Normally this is the last backend-confirmed payload on its own
 * channels; before any apply (OFF turned the firmware lighting off)
 * or after the user changed settings while off, it is the current
 * studio settings instead, so "Synced" never describes hardware
 * showing something else.
 */
export function resolvePowerOnAction(args: {
  lastApplied: LastApplied | ApplyPayload | null;
  lighting: LightingState;
  backendEffects: string[];
  selected: string[];
  controllableChannels: string[];
  settingsChangedWhileOff: boolean;
}): PowerOnAction | null {
  const { lighting, backendEffects, selected, controllableChannels } = args;
  const controllable = new Set(controllableChannels);
  // Accept the plain ApplyPayload shape too (older callers/tests).
  const lastApplied: LastApplied | null =
    args.lastApplied === null
      ? null
      : 'kind' in args.lastApplied
        ? args.lastApplied
        : { kind: 'effect', payload: args.lastApplied };
  const lastChannels = (lastApplied?.payload.channels ?? []).filter((channel) =>
    controllable.has(channel),
  );
  if (lastApplied && !args.settingsChangedWhileOff) {
    return lastChannels.length > 0
      ? ({
          kind: lastApplied.kind,
          payload: { ...lastApplied.payload, channels: lastChannels },
        } as PowerOnAction)
      : null;
  }
  const selectedControllable = selected.filter((channel) => controllable.has(channel));
  const channels =
    lastChannels.length > 0
      ? lastChannels
      : selectedControllable.length > 0
        ? selectedControllable
        : [...controllableChannels];
  if (channels.length === 0) return null;
  // Raw colour/stops plus saturation/illumination: the backend
  // applies the transform once, in the renderer or the EC36 path.
  if (lighting.studioMode === 'custom') {
    const colors = lighting.gradientStops.slice(0, 8);
    if (colors.length < 2) return null;
    return {
      kind: 'custom',
      payload: {
        channels,
        effect: 'custom',
        colors,
        brightness: lighting.brightness,
        speed: lighting.speed,
        saturation: lighting.saturation,
        illumination: lighting.illumination,
      },
    };
  }
  const effect = backendEffectName(lighting.effect, backendEffects);
  if (effect === null) return null;
  if (effectUsesGradient(lighting.effect)) {
    const colors = lighting.gradientStops.slice(0, 8);
    if (colors.length < 2) return null;
    return {
      kind: 'custom',
      payload: {
        channels,
        effect,
        colors,
        brightness: lighting.brightness,
        speed: lighting.speed,
        saturation: lighting.saturation,
        illumination: lighting.illumination,
      },
    };
  }
  return {
    kind: 'effect',
    payload: {
      channels,
      effect,
      color: lighting.color,
      brightness: lighting.brightness,
      speed: lighting.speed,
      saturation: lighting.saturation,
      illumination: lighting.illumination,
    },
  };
}

/** Preset-effect view of resolvePowerOnAction (null for custom). */
export function resolvePowerOnPayload(args: {
  lastApplied: LastApplied | ApplyPayload | null;
  lighting: LightingState;
  backendEffects: string[];
  selected: string[];
  controllableChannels: string[];
  settingsChangedWhileOff: boolean;
}): ApplyPayload | null {
  const action = resolvePowerOnAction(args);
  return action && action.kind === 'effect' ? action.payload : null;
}

// ---------------------------------------------------------------------------
// Devices / zones / compatibility rows, derived from the real detect result.
// "Synced" is earned only by a successful backend apply; before that a
// controllable device is "Selected" / "Not selected", and anything the
// backend cannot control says so plainly.
// ---------------------------------------------------------------------------

export type DeviceStatus = 'active' | 'off' | 'unsupported';

export type Device = {
  id: string;
  name: string;
  subtitle: string;
  vendor: string;
  icon: LucideIcon;
  /** Toggle usable: backend can actually control this device. */
  supported: boolean;
  /** All of its channels are selected for the next apply. */
  enabled: boolean;
  channels: string[];
  status: DeviceStatus;
  statusLabel: string;
};

export type Zone = {
  id: string;
  name: string;
  detail: string;
  icon: LucideIcon;
  channel: string | null;
  /** Every channel this row toggles (motherboard row = headers when
   *  the board has no onboard lights of its own). */
  channels: string[];
  controllable: boolean;
  selected: boolean;
  status: DeviceStatus;
  statusLabel: string;
  /** Header LED ceiling from the Neuro Engine, shown via the (i) icon. */
  maxLeds?: number | null;
};

/** Compatibility statuses: exactly these five, everywhere. */
export type CompatibilityStatus =
  | 'VERIFIED'
  | 'COMPATIBLE'
  | 'DETECTED ONLY'
  | 'UNSUPPORTED'
  | 'NOT VERIFIED';

export type CompatRow = {
  id: string;
  title: string;
  detail: string;
  badge: CompatibilityStatus;
  supported: boolean;
};

export type PeripheralCategory =
  | 'mouse'
  | 'keyboard'
  | 'headset'
  | 'mousepad'
  | 'peripheral';

/** A peripheral the Neuro Engine actually detected as present. */
export type PeripheralView = {
  id: string;
  name: string;
  category: PeripheralCategory;
  /** Clean display label ("Keyboard", "Headset", "Mousepad", …). */
  categoryLabel: string;
  icon: LucideIcon;
  /** Real lighting control verified by the Neuro Engine. */
  controllable: boolean;
  /** Official SDK apply path (Razer Chroma; Synapse must run). */
  sdkApply: boolean;
  statusLabel: CompatibilityStatus;
  /** Plain-language capability note; no fake controls when read-only. */
  note: string;
};

export type HardwareView = {
  devices: Device[];
  zones: Zone[];
  compatRows: CompatRow[];
  /** Board profiles (COMPATIBLE, physical test NOT VERIFIED). */
  boardProfiles: BoardProfileInfo[];
  /** Independent vendor adapters; detection != controllability. */
  adapters: AdapterInfo[];
  /** Present peripherals only, for the hub and Settings. */
  peripherals: PeripheralView[];
  /** Every channel the backend can control right now. */
  controllableChannels: string[];
};

// Exact VERIFIED status only enables control: a loose match would
// let words like "compatible" or "not-verified" enable control.
// Legacy spellings map onto the five canonical labels.
const VERIFIED_CONTROL = /^verified$/i;

export function canonicalStatus(status: string): CompatibilityStatus {
  const normalized = status.trim().toLowerCase().replace(/[\s_]+/g, '-');
  if (
    normalized === 'verified' ||
    normalized === 'fully-supported' ||
    normalized === 'partially-supported' ||
    normalized === 'supported'
  )
    return 'VERIFIED';
  if (normalized === 'compatible') return 'COMPATIBLE';
  if (normalized === 'detected-only' || normalized === 'detected')
    return 'DETECTED ONLY';
  if (normalized === 'unsupported') return 'UNSUPPORTED';
  return 'NOT VERIFIED';
}

/**
 * Badge for hardware we cannot control: the backend's canonical
 * status (COMPATIBLE stays COMPATIBLE, e.g. Corsair RAM or an
 * ASUS PRIME X570 board), except VERIFIED — that badge is earned
 * only by a verified controllable path, so a verified-sounding
 * status without control reads DETECTED ONLY.
 */
function uncontrollableBadge(status: string): CompatibilityStatus {
  const badge = canonicalStatus(status);
  return badge === 'VERIFIED' ? 'DETECTED ONLY' : badge;
}

/**
 * Display label for a peripheral category, shared by the dashboard
 * hub, Settings and Compatibility rows. Single words (headset,
 * mousepad) and separator/alias spellings (mouse-pad, mouse_pad,
 * headphones, HEADSET) all read as one clean label.
 */
export function peripheralCategoryLabel(category: string): string {
  const normalized = category.trim().toLowerCase().replace(/[\s_]+/g, '-');
  if (!normalized) return 'Peripheral';
  if (normalized === 'mousepad' || normalized === 'mouse-pad') return 'Mousepad';
  if (
    normalized === 'headset' ||
    normalized === 'headphone' ||
    normalized === 'headphones'
  )
    return 'Headset';
  return normalized
    .split('-')
    .filter(Boolean)
    .map((word) => word.charAt(0).toUpperCase() + word.slice(1))
    .join(' ');
}

/** Backend category string -> the category the UI groups/icons by. */
function peripheralCategory(category: string): PeripheralCategory {
  const normalized = category.trim().toLowerCase().replace(/[\s_]+/g, '-');
  if (normalized === 'mouse' || normalized === 'keyboard') return normalized;
  if (
    normalized === 'headset' ||
    normalized === 'headphone' ||
    normalized === 'headphones'
  )
    return 'headset';
  if (normalized === 'mousepad' || normalized === 'mouse-pad') return 'mousepad';
  return 'peripheral';
}

const PERIPHERAL_ICONS: Record<PeripheralCategory, LucideIcon> = {
  keyboard: Keyboard,
  mouse: Mouse,
  headset: Headphones,
  mousepad: RectangleHorizontal,
  peripheral: Keyboard,
};

type ChannelState = { status: DeviceStatus; statusLabel: string };

function channelGroupState(
  channels: string[],
  controllable: boolean,
  uncontrollableLabel: string,
  selected: ReadonlySet<string>,
  applied: ReadonlySet<string>,
  lightingEnabled: boolean,
): ChannelState {
  if (!controllable || channels.length === 0) {
    return { status: 'unsupported', statusLabel: uncontrollableLabel };
  }
  const appliedCount = channels.filter((channel) => applied.has(channel)).length;
  if (appliedCount === channels.length) return { status: 'active', statusLabel: 'Synced' };
  if (appliedCount > 0) return { status: 'active', statusLabel: 'Partially synced' };
  if (!lightingEnabled) return { status: 'off', statusLabel: 'Off' };
  const selectedCount = channels.filter((channel) => selected.has(channel)).length;
  if (selectedCount === channels.length) return { status: 'off', statusLabel: 'Selected' };
  if (selectedCount > 0) return { status: 'off', statusLabel: 'Partially selected' };
  return { status: 'off', statusLabel: 'Not selected' };
}

function ramSummary(detect: DetectResult): string {
  const modules = detect.ram;
  if (modules.length === 0) return 'Not detected';
  const first = modules[0];
  const name = [first.brand || first.manufacturer, first.partNumber]
    .filter(Boolean)
    .join(' ')
    .trim();
  const capacities = modules
    .map((module) => module.capacityMb)
    .filter((capacity): capacity is number => capacity !== null && capacity > 0);
  let size = '';
  if (capacities.length === modules.length && capacities.every((c) => c === capacities[0])) {
    size = `${modules.length}×${Math.round(capacities[0] / 1024)}GB`;
  } else if (capacities.length > 0) {
    size = `${Math.round(capacities.reduce((sum, c) => sum + c, 0) / 1024)}GB total`;
  }
  return [name || 'Memory module', size].filter(Boolean).join(' · ');
}

/**
 * Optional backend note for a RAM module (e.g. why a COMPATIBLE
 * module is not controllable yet). RamInfo does not declare
 * statusNote yet, so read it defensively: when the backend starts
 * sending it, the compatibility detail shows it as-is.
 */
function ramStatusNote(module: DetectResult['ram'][number]): string | null {
  const note = (module as { statusNote?: unknown }).statusNote;
  return typeof note === 'string' && note.trim() !== '' ? note.trim() : null;
}

export function buildHardwareView(
  detect: DetectResult | null,
  selected: ReadonlySet<string>,
  applied: ReadonlySet<string>,
  lightingEnabled: boolean,
): HardwareView {
  if (!detect) {
    const detecting = (id: string, name: string, icon: LucideIcon): Device => ({
      id,
      name,
      subtitle: 'Detecting…',
      vendor: 'Detecting…',
      icon,
      supported: false,
      enabled: false,
      channels: [],
      status: 'unsupported',
      statusLabel: 'Detecting…',
    });
    return {
      devices: [
        detecting('motherboard', 'Motherboard', Cpu),
        detecting('argb', 'ARGB Headers', Cable),
        detecting('ram', 'RAM', MemoryStick),
        detecting('peripherals', 'Peripherals', Keyboard),
      ],
      zones: [
        {
          id: 'detecting',
          name: 'Detecting hardware…',
          detail: 'Waiting for the Neuro Engine',
          icon: Fan,
          channel: null,
          channels: [],
          controllable: false,
          selected: false,
          status: 'unsupported',
          statusLabel: 'Detecting…',
        },
      ],
      peripherals: [],
      compatRows: [
        {
          id: 'detecting',
          title: 'Detecting hardware…',
          detail: 'Waiting for the Neuro Engine',
          badge: 'DETECTED ONLY',
          supported: false,
        },
      ],
      controllableChannels: [],
      boardProfiles: [],
      adapters: [],
    };
  }

  const controller = detect.controllerPresent;
  // Detection alone is not proof of a writable path. Motherboard /
  // headers are controllable only from the backend's explicit
  // capability (controllableChannels, or a header's own
  // controllable/verified status) on a probe-verified controller
  // that is not in safe mode. The motherboard card also counts as
  // controllable when only headers are listed, because on a board
  // with no onboard lights that card toggles the headers.
  const capabilityGate = controller && detect.probeOk && !detect.conflict.safeMode;
  const backendWritable = capabilityGate
    ? new Set(detect.controllableChannels ?? [])
    : new Set<string>();
  const headerControllable = (header: (typeof detect.headers)[number]) =>
    capabilityGate &&
    (header.controllable === true ||
      backendWritable.has(header.key) ||
      VERIFIED_CONTROL.test(header.status));
  const headerChannels = detect.headers
    .filter(headerControllable)
    .map((header) => header.key);
  const motherboardControllable =
    controller &&
    detect.motherboard.present &&
    capabilityGate &&
    (backendWritable.has('onboard') ||
      headerChannels.length > 0 ||
      VERIFIED_CONTROL.test(detect.motherboard.status));
  const argbControllable = headerChannels.length > 0;
  // RAM / peripherals stay grey until the backend reports verified control.
  const ramControllable =
    detect.ram.length > 0 &&
    detect.ram.every((module) => module.rgbCapable && VERIFIED_CONTROL.test(module.status));
  const presentPeripherals = detect.peripherals.filter((peripheral) => peripheral.present);
  const peripheralsControllable =
    presentPeripherals.length > 0 &&
    presentPeripherals.every((peripheral) => VERIFIED_CONTROL.test(peripheral.status));

  // Onboard lights exist only when the probe counted some. A board
  // with none (onboardLeds 0) must never put 'onboard' in an apply:
  // the Motherboard card/zone then toggles the ARGB headers, which
  // are the lights this motherboard actually has.
  const onboardPresent =
    motherboardControllable &&
    backendWritable.has('onboard') &&
    detect.motherboard.onboardLeds > 0;
  const argbChannels = argbControllable ? headerChannels : [];
  const motherboardChannels = onboardPresent
    ? ['onboard']
    : motherboardControllable
      ? argbChannels
      : [];
  const ramChannels = ramControllable ? ['ram'] : [];
  const peripheralChannels = peripheralsControllable ? ['peripherals'] : [];
  const controllableChannels = [
    ...(onboardPresent ? ['onboard'] : []),
    ...argbChannels,
    ...ramChannels,
    ...peripheralChannels,
  ];

  const configuredLeds = detect.headers.reduce(
    (sum, header) => sum + (header.configuredLeds ?? 0),
    0,
  );
  const argbSubtitle =
    detect.headers.length === 0
      ? 'Not detected'
      : `${detect.headers.length} header${detect.headers.length === 1 ? '' : 's'} detected` +
        (configuredLeds > 0 ? ` · ${configuredLeds} LEDs configured` : '');
  const ramStatusLabel =
    detect.ram.length === 0
      ? 'NOT VERIFIED'
      : ramControllable
        ? 'VERIFIED'
        : uncontrollableBadge(detect.ram[0].status);
  const peripheralStatusLabel =
    presentPeripherals.length === 0
      ? 'NOT VERIFIED'
      : peripheralsControllable
        ? 'VERIFIED'
        : uncontrollableBadge(presentPeripherals[0].status);

  const makeDevice = (
    base: Omit<Device, 'enabled' | 'status' | 'statusLabel'>,
    uncontrollableLabel: string,
  ): Device => {
    const state = channelGroupState(
      base.channels,
      base.supported,
      uncontrollableLabel,
      selected,
      applied,
      lightingEnabled,
    );
    return {
      ...base,
      enabled:
        base.supported &&
        base.channels.length > 0 &&
        base.channels.every((channel) => selected.has(channel)),
      status: state.status,
      statusLabel: state.statusLabel,
    };
  };

  const devices: Device[] = [
    makeDevice(
      {
        id: 'motherboard',
        name: 'Motherboard',
        subtitle: detect.motherboard.present
          ? (detect.motherboard.model ?? 'Model unknown')
          : 'Not detected',
        // Real vendor when the backend reports one; the ASUS-only
        // truth stays either way.
        vendor: detect.motherboard.vendor
          ? `${detect.motherboard.vendor} · ASUS motherboards only for now`
          : 'ASUS motherboards only for now',
        icon: Cpu,
        supported: motherboardControllable && motherboardChannels.length > 0,
        channels: motherboardChannels,
      },
      detect.motherboard.present
        ? uncontrollableBadge(detect.motherboard.status)
        : 'NOT VERIFIED',
    ),
    makeDevice(
      {
        id: 'argb',
        name: 'ARGB Headers',
        subtitle: argbSubtitle,
        vendor: '5V addressable',
        icon: Cable,
        supported: argbControllable,
        channels: argbChannels,
      },
      detect.headers.length === 0 ? 'NOT VERIFIED' : 'UNSUPPORTED',
    ),
    makeDevice(
      {
        id: 'ram',
        name: 'RAM',
        subtitle: ramSummary(detect),
        vendor:
          detect.ram.length === 0
            ? 'Not detected'
            : ramControllable
              ? 'Verified control'
              : ramStatusLabel,
        icon: MemoryStick,
        supported: ramControllable,
        channels: ramChannels,
      },
      ramStatusLabel,
    ),
    makeDevice(
      {
        id: 'peripherals',
        name: 'Peripherals',
        subtitle:
          presentPeripherals.length === 0
            ? 'Not detected'
            : presentPeripherals.map((peripheral) => peripheral.name).join(', '),
        vendor:
          presentPeripherals.length === 0 ? 'Not detected' : peripheralStatusLabel,
        icon: Keyboard,
        supported: peripheralsControllable,
        channels: peripheralChannels,
      },
      peripheralStatusLabel,
    ),
  ];

  const zones: Zone[] = [];
  const zoneState = (channel: string, controllable: boolean, label: string) =>
    channelGroupState([channel], controllable, label, selected, applied, lightingEnabled);

  if (detect.motherboard.present || motherboardControllable) {
    const zoneControllable =
      motherboardControllable && motherboardChannels.length > 0;
    const state = channelGroupState(
      motherboardChannels,
      zoneControllable,
      uncontrollableBadge(detect.motherboard.status),
      selected,
      applied,
      lightingEnabled,
    );
    zones.push({
      id: 'onboard',
      name: 'Motherboard',
      detail: detect.motherboard.model ?? 'Onboard lighting',
      icon: Cpu,
      channel: motherboardChannels[0] ?? null,
      channels: motherboardChannels,
      controllable: zoneControllable,
      selected:
        zoneControllable &&
        motherboardChannels.every((channel) => selected.has(channel)),
      status: state.status,
      statusLabel: state.statusLabel,
    });
  }
  for (const header of detect.headers) {
    const thisControllable = headerControllable(header);
    const state = zoneState(header.key, thisControllable, 'UNSUPPORTED');
    const ledDetail =
      header.configuredLeds !== null && header.configuredLeds > 0
        ? `${header.configuredLeds} LEDs configured`
        : 'LED count not configured';
    zones.push({
      id: header.key,
      name: header.label,
      detail: ledDetail,
      maxLeds: header.maxLeds,
      icon: Fan,
      channel: thisControllable ? header.key : null,
      channels: thisControllable ? [header.key] : [],
      controllable: thisControllable,
      selected: selected.has(header.key),
      status: state.status,
      statusLabel: state.statusLabel,
    });
  }
  if (zones.length === 0) {
    zones.push(
      {
        id: 'motherboard-missing',
        name: 'Motherboard',
        detail: 'ASUS motherboards only for now',
        icon: Cpu,
        channel: null,
        channels: [],
        controllable: false,
        selected: false,
        status: 'unsupported',
        statusLabel: 'NOT VERIFIED',
      },
      {
        id: 'argb-missing',
        name: 'ARGB Headers',
        detail: '5V addressable',
        icon: Cable,
        channel: null,
        channels: [],
        controllable: false,
        selected: false,
        status: 'unsupported',
        statusLabel: 'NOT VERIFIED',
      },
    );
  }

  // Dynamic compatibility: ONLY hardware the Neuro Engine actually
  // detected on this system — the installed motherboard, its ARGB
  // (and counted 12V) headers, the installed RAM modules and the
  // present peripherals. No vendor/company catalogue, no
  // "not detected" placeholder rows: if the Neuro Engine sent no
  // data for something, it does not appear. Every row is exactly
  // Canonical five statuses only; VERIFIED is the only control state.
  const compatRows: CompatRow[] = [];
  if (detect.motherboard.present) {
    compatRows.push({
      id: 'motherboard',
      title: detect.motherboard.model ?? 'Motherboard',
      detail: `Motherboard${
        detect.motherboard.vendor ? ` · ${detect.motherboard.vendor}` : ''
      }${detect.firmware ? ` · firmware ${detect.firmware}` : ''}`,
      // Backend status when not controllable (X570 family reads
      // COMPATIBLE); VERIFIED only on a controllable board.
      badge: motherboardControllable
        ? 'VERIFIED'
        : uncontrollableBadge(detect.motherboard.status),
      supported: motherboardControllable,
    });
  }
  // GPU: real detection, DETECTED ONLY unless the backend ever
  // verifies control for the exact card (GTX 960: no RGB claim).
  (detect.gpus ?? [])
    .filter((gpu) => gpu.present)
    .forEach((gpu, index) => {
      compatRows.push({
        id: `gpu-${index}`,
        title: `${gpu.vendor} ${gpu.model} — GPU`,
        detail: gpu.note || gpu.name,
        badge: gpu.controllable ? 'VERIFIED' : uncontrollableBadge(gpu.status),
        supported: gpu.controllable,
      });
    });

  for (const header of detect.headers) {
    compatRows.push({
      id: `header-${header.key}`,
      title: header.label,
      detail: `ARGB header · ${
        header.configuredLeds !== null && header.configuredLeds > 0
          ? `${header.configuredLeds} LEDs configured`
          : 'LED count not configured'
      }`,
      badge: headerControllable(header) ? 'VERIFIED' : 'DETECTED ONLY',
      supported: headerControllable(header),
    });
  }
  if (detect.motherboard.rgb12vHeaders > 0) {
    compatRows.push({
      id: 'rgb-12v',
      title: '12V RGB Headers',
      detail: `RGB · 12V non-addressable · ${detect.motherboard.rgb12vHeaders} header${
        detect.motherboard.rgb12vHeaders === 1 ? '' : 's'
      } detected`,
      badge: 'DETECTED ONLY',
      supported: false,
    });
  }
  detect.ram.forEach((module, index) => {
    // Backend status per module (Corsair Vengeance RGB Pro reads
    // COMPATIBLE); VERIFIED only when RAM control is verified.
    const badge = ramControllable
      ? 'VERIFIED'
      : uncontrollableBadge(module.status);
    compatRows.push({
      id: `ram-${module.locator || index}`,
      title:
        [module.brand || module.manufacturer, module.partNumber]
          .filter(Boolean)
          .join(' ') || 'Memory module',
      // Backend statusNote when sent, else the status word itself.
      detail: `RAM${module.locator ? ` · ${module.locator}` : ''}${
        module.capacityMb ? ` · ${Math.round(module.capacityMb / 1024)}GB` : ''
      } · ${ramStatusNote(module) ?? badge}`,
      badge,
      supported: ramControllable,
    });
  });
  presentPeripherals.forEach((peripheral, index) => {
    compatRows.push({
      id: `peripheral-${index}`,
      title: peripheral.name,
      detail: peripheralCategoryLabel(peripheral.category),
      badge: peripheralsControllable
        ? 'VERIFIED'
        : uncontrollableBadge(peripheral.status),
      supported: peripheralsControllable,
    });
  });

  // Peripheral hub/settings view: present devices only. Control is
  // offered only when the Neuro Engine verified it for every present
  // peripheral (the grouped 'peripherals' channel); Glorious/Bloody
  // class devices are detected-only and say so, with no fake slider.
  const peripherals: PeripheralView[] = presentPeripherals.map(
    (peripheral, index) => {
      const category = peripheralCategory(peripheral.category);
      const unsupported =
        peripheral.status.trim().toLowerCase().replace(/[\s_]+/g, '-') ===
        'unsupported';
      return {
        id: `peripheral-${index}`,
        name: peripheral.name,
        category,
        categoryLabel: peripheralCategoryLabel(peripheral.category),
        icon: PERIPHERAL_ICONS[category],
        controllable: peripheralsControllable,
        sdkApply: peripheral.sdkApply === true,
        statusLabel: peripheralsControllable
          ? 'VERIFIED'
          : uncontrollableBadge(peripheral.status),
        note: peripheralsControllable
          ? 'Lighting control verified by the Neuro Engine.'
          : peripheral.sdkApply === true
            ? 'COMPATIBLE — colour applies through the official Razer Chroma SDK (Razer Synapse must be running; physical test pending).'
            : unsupported
            ? 'DETECTED ONLY — lighting control is not supported for this device yet.'
            : 'DETECTED ONLY — the Neuro Engine can see this device but cannot control its lighting yet.',
      };
    },
  );

  return {
    devices,
    zones,
    compatRows,
    boardProfiles: detect.boardProfiles ?? [],
    adapters: detect.adapters ?? [],
    peripherals,
    controllableChannels,
  };
}
