import {
  Cable,
  Cpu,
  Fan,
  House,
  Info,
  Keyboard,
  MemoryStick,
  Palette,
  RefreshCw,
  Settings,
  ShieldCheck,
  type LucideIcon,
} from 'lucide-react';
import type { DetectResult } from './nrgb-backend';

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
] as const;

export type EffectId = (typeof EFFECTS)[number]['id'];

const EFFECT_BACKEND_CANDIDATES: Record<EffectId, string[]> = {
  rainbow: ['rainbow', 'rainbow-wave', 'wave'],
  static: ['static', 'solid', 'fixed'],
  breathing: ['breathing', 'breath', 'pulse', 'fade'],
  cycle: ['cycle', 'spectrum-cycle', 'spectrum', 'color-cycle', 'colour-cycle'],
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

export const SWATCHES = [
  { name: 'Red', value: '#ff3b5c' },
  { name: 'Orange', value: '#ff8a3d' },
  { name: 'Yellow', value: '#ffd43b' },
  { name: 'Green', value: '#3ddc84' },
  { name: 'Cyan', value: '#22d3ee' },
  { name: 'Blue', value: '#3b82f6' },
  { name: 'Violet', value: '#8b5cf6' },
];

export type LightingState = {
  enabled: boolean;
  effect: EffectId;
  color: string;
  brightness: number;
  speed: number;
};

export const INITIAL_LIGHTING: LightingState = {
  enabled: true,
  effect: 'rainbow',
  color: '#8b5cf6',
  brightness: 80,
  speed: 55,
};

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
};

export type CompatRow = {
  id: string;
  title: string;
  detail: string;
  badge: string;
  supported: boolean;
};

export type HardwareView = {
  devices: Device[];
  zones: Zone[];
  compatRows: CompatRow[];
  /** Every channel the backend can control right now. */
  controllableChannels: string[];
};

// Exact verified statuses only: a loose match would let words like
// "partially-supported" or "not-verified" enable control.
const VERIFIED_CONTROL = /^(verified|verified[- ]control|controllable|supported)$/i;

function humanStatus(status: string): string {
  const normalized = status.trim().toLowerCase().replace(/[\s_]+/g, '-');
  if (normalized === 'detected-only' || normalized === 'detected') return 'Detected only';
  if (normalized === 'not-detected') return 'Not detected';
  if (normalized === 'unsupported') return 'Not supported';
  if (VERIFIED_CONTROL.test(normalized) || normalized === 'supported') return 'Supported';
  return status;
}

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
          detail: 'Waiting for the backend',
          icon: Fan,
          channel: null,
          channels: [],
          controllable: false,
          selected: false,
          status: 'unsupported',
          statusLabel: 'Detecting…',
        },
      ],
      compatRows: [
        {
          id: 'detecting',
          title: 'Detecting hardware…',
          detail: 'Waiting for the backend',
          badge: 'Detecting…',
          supported: false,
        },
      ],
      controllableChannels: [],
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
      ? 'Not detected'
      : ramControllable
        ? 'Supported'
        : humanStatus(detect.ram[0].status) === 'Supported'
          ? 'Detected only'
          : humanStatus(detect.ram[0].status);
  const peripheralStatusLabel =
    presentPeripherals.length === 0
      ? 'Not detected'
      : peripheralsControllable
        ? 'Supported'
        : humanStatus(presentPeripherals[0].status) === 'Supported'
          ? 'Detected only'
          : humanStatus(presentPeripherals[0].status);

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
      detect.motherboard.present ? humanStatus(detect.motherboard.status) : 'Not detected',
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
      detect.headers.length === 0 ? 'Not detected' : 'Not supported',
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
      humanStatus(detect.motherboard.status),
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
    const state = zoneState(header.key, thisControllable, 'Not supported');
    const ledDetail =
      header.configuredLeds !== null && header.configuredLeds > 0
        ? `${header.configuredLeds} LEDs configured`
        : 'LED count not configured';
    zones.push({
      id: header.key,
      name: header.label,
      detail:
        header.maxLeds !== null ? `${ledDetail} · max ${header.maxLeds}` : ledDetail,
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
        statusLabel: 'Not detected',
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
        statusLabel: 'Not detected',
      },
    );
  }

  // Rows the backend can only detect (12V headers, other vendors, RAM
  // brands) stay grey with an honest badge — never "Supported" until
  // control is verified, whatever word the backend used.
  const greyBadge = (status: string) =>
    humanStatus(status) === 'Supported' ? 'Detected only' : humanStatus(status);

  const compatRows: CompatRow[] = [
    {
      id: 'motherboard',
      title: detect.motherboard.present
        ? (detect.motherboard.model ?? 'Motherboard')
        : 'Motherboard',
      detail: `Motherboard${
        detect.motherboard.vendor ? ` · ${detect.motherboard.vendor}` : ''
      } · ASUS motherboards only for now${
        detect.firmware ? ` · firmware ${detect.firmware}` : ''
      }`,
      badge: motherboardControllable
        ? 'Supported'
        : detect.motherboard.present
          ? humanStatus(detect.motherboard.status)
          : 'Not detected',
      supported: motherboardControllable,
    },
    ...detect.vendors.map((vendor, index) => ({
      id: `vendor-${index}`,
      title: vendor.name,
      detail: 'Motherboard vendor · ASUS motherboards only for now',
      badge: greyBadge(vendor.status),
      supported: false,
    })),
    ...(detect.headers.length > 0
      ? detect.headers.map((header) => ({
          id: `header-${header.key}`,
          title: header.label,
          detail: `ARGB header · ${
            header.configuredLeds !== null && header.configuredLeds > 0
              ? `${header.configuredLeds} LEDs configured`
              : 'LED count not configured'
          }${header.maxLeds !== null ? ` · max ${header.maxLeds}` : ''}`,
          badge: headerControllable(header) ? 'Supported' : 'Not supported',
          supported: headerControllable(header),
        }))
      : [
          {
            id: 'argb',
            title: 'ARGB Headers',
            detail: 'ARGB · 5V addressable',
            badge: 'Not detected',
            supported: false,
          },
        ]),
    // 12V RGB headers are not addressable and are never driven —
    // shown detected-only, and only when the backend counted some.
    ...(detect.motherboard.rgb12vHeaders > 0
      ? [
          {
            id: 'rgb-12v',
            title: '12V RGB Headers',
            detail: `RGB · 12V non-addressable · ${detect.motherboard.rgb12vHeaders} header${
              detect.motherboard.rgb12vHeaders === 1 ? '' : 's'
            } detected`,
            badge: greyBadge(detect.motherboard.rgb12vStatus ?? 'detected-only'),
            supported: false,
          },
        ]
      : []),
    ...(detect.ram.length > 0
      ? detect.ram.map((module, index) => ({
          id: `ram-${module.locator || index}`,
          title:
            [module.brand || module.manufacturer, module.partNumber]
              .filter(Boolean)
              .join(' ') || 'Memory module',
          detail: `RAM${module.locator ? ` · ${module.locator}` : ''}${
            module.capacityMb ? ` · ${Math.round(module.capacityMb / 1024)}GB` : ''
          } · ${humanStatus(module.status)}`,
          badge: ramControllable
            ? 'Supported'
            : humanStatus(module.status) === 'Supported'
              ? 'Detected only'
              : humanStatus(module.status),
          supported: ramControllable,
        }))
      : [
          {
            id: 'ram',
            title: 'RAM',
            detail: 'Memory · detected modules appear here',
            badge: 'Not detected',
            supported: false,
          },
        ]),
    ...detect.ramBrands.map((entry, index) => ({
      id: `ram-brand-${index}`,
      title: entry.brand,
      detail: 'RAM brand · read-only until control is verified',
      badge: greyBadge(entry.status),
      supported: false,
    })),
    ...(detect.peripherals.length > 0
      ? detect.peripherals.map((peripheral, index) => ({
          id: `peripheral-${index}`,
          title: peripheral.name,
          detail: `${peripheral.category || 'Peripheral'} · ${
            peripheral.present ? humanStatus(peripheral.status) : 'Not detected'
          }`,
          badge: !peripheral.present
            ? 'Not detected'
            : peripheralsControllable
              ? 'Supported'
              : humanStatus(peripheral.status) === 'Supported'
                ? 'Detected only'
                : humanStatus(peripheral.status),
          supported: peripheralsControllable && peripheral.present,
        }))
      : [
          {
            id: 'peripherals',
            title: 'Peripherals',
            detail: 'Peripheral lighting',
            badge: 'Not detected',
            supported: false,
          },
        ]),
  ];

  return { devices, zones, compatRows, controllableChannels };
}
