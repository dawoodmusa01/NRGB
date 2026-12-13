import { memo, useCallback, useEffect, useState } from 'react';
import { RefreshCw } from 'lucide-react';
import { cn } from '@/lib/utils';
import {
  EFFECTS,
  INITIAL_LIGHTING,
  backendEffectName,
  effectUsesGradient,
  type CompatRow,
  type Device,
  type LightingState,
  type PeripheralView,
} from '@/lib/nrgb-data';
import {
  getCapabilitiesBackend,
  getConflictsBackend,
  getStatusBackend,
  profileApplyBackend,
  profileDeleteBackend,
  profileListBackend,
  profileSaveBackend,
  releaseOwnershipBackend,
  type AdapterInfo,
  type BoardProfileInfo,
  type DiagnosticResult,
  type NrgbSettings,
  type SavedProfile,
} from '@/lib/nrgb-backend';
import { Card, Logo, StatusDot, Switch } from './primitives';

const secondaryButtonClass =
  'flex h-10 items-center gap-2 rounded-lg border border-border px-4 text-sm transition-colors duration-200 ease-out hover:border-primary/60 hover:bg-accent focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring disabled:cursor-not-allowed disabled:opacity-50 disabled:hover:border-border disabled:hover:bg-transparent';

type DeviceListProps = {
  devices: Device[];
  onToggleDevice: (id: string) => void;
  onSyncAll: () => void;
};

function SyncCenterInner({ devices, onToggleDevice, onSyncAll }: DeviceListProps) {
  const supported = devices.filter((device) => device.supported);
  const canSelectAll =
    supported.length > 0 && supported.some((device) => !device.enabled);
  return (
    <Card aria-labelledby="sync-title" className="flex flex-col gap-4">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <h2 id="sync-title" className="text-[22px] font-bold">
          Lighting devices
        </h2>
        <button
          type="button"
          onClick={onSyncAll}
          disabled={!canSelectAll}
          title={
            supported.length === 0
              ? 'No supported devices detected'
              : !canSelectAll
                ? 'All supported devices are already selected'
                : undefined
          }
          className="flex h-10 items-center gap-2 rounded-lg border border-border px-4 text-sm transition-all duration-200 ease-out hover:border-primary/60 hover:bg-accent focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring disabled:cursor-not-allowed disabled:opacity-50 disabled:hover:border-border disabled:hover:bg-transparent"
        >
          <RefreshCw aria-hidden className="h-4 w-4 text-primary" />
          Select all supported
        </button>
      </div>
      <ul className="flex flex-col divide-y divide-border">
        {devices.map((device) => {
          const status = device.status;
          const Icon = device.icon;
          return (
            <li key={device.id} className="flex items-center gap-4 py-4">
              <Icon
                aria-hidden
                strokeWidth={1.5}
                className={cn(
                  'h-8 w-8 shrink-0',
                  device.supported ? 'text-primary' : 'text-muted-foreground',
                )}
              />
              <div className="flex min-w-0 flex-1 flex-col">
                <span className="font-medium">{device.name}</span>
                <span className="flex items-center gap-2 text-[13px] text-muted-foreground">
                  <StatusDot status={status} />
                  {device.statusLabel}
                </span>
              </div>
              <Switch
                checked={device.enabled}
                disabled={!device.supported}
                onCheckedChange={() => onToggleDevice(device.id)}
                label={`Select ${device.name}`}
              />
            </li>
          );
        })}
      </ul>
    </Card>
  );
}

function CompatibilityInner({
  rows,
  boardProfiles = [],
  adapters = [],
}: {
  rows: CompatRow[];
  boardProfiles?: BoardProfileInfo[];
  adapters?: AdapterInfo[];
}) {
  return (
    <div className="flex flex-col gap-6">
    <Card aria-labelledby="compat-title" className="flex flex-col gap-4">
      <h2 id="compat-title" className="text-[22px] font-bold">
        Detected hardware
      </h2>
      {rows.length === 0 ? (
        <p className="py-4 text-sm leading-relaxed text-muted-foreground">
          No hardware detected yet. When the Neuro Engine finds your
          motherboard, headers, RAM, mouse or keyboard, they will appear
          here with their real support status.
        </p>
      ) : (
      <ul className="flex flex-col divide-y divide-border">
        {rows.map((row) => (
          <li key={row.id} className="flex flex-wrap items-center justify-between gap-3 py-4">
            <div className="flex flex-col">
              <span className="font-medium">{row.title}</span>
              <span className="text-[13px] text-muted-foreground">{row.detail}</span>
            </div>
            <span
              className={cn(
                'rounded-full border px-3 py-1 text-xs font-medium',
                row.supported
                  ? 'border-success/40 bg-success/10 text-success'
                  : 'border-border bg-secondary text-muted-foreground',
              )}
            >
              {row.badge}
            </span>
          </li>
        ))}
      </ul>
      )}
    </Card>

    {boardProfiles.length > 0 && (
      <Card aria-labelledby="profiles-title" className="flex flex-col gap-4">
        <h2 id="profiles-title" className="text-[22px] font-bold">
          Board profiles
        </h2>
        <p className="text-sm leading-relaxed text-muted-foreground">
          Profiles come from published specifications. COMPATIBLE is
          not VERIFIED: no command is sent to these boards until the
          exact controller is physically verified.
        </p>
        <ul className="flex flex-col divide-y divide-border">
          {boardProfiles.map((profile) => (
            <li
              key={profile.id}
              className="flex flex-wrap items-center justify-between gap-3 py-4"
            >
              <div className="flex flex-col">
                <span className="font-medium">
                  {profile.manufacturer} {profile.model}
                </span>
                <span className="text-[13px] text-muted-foreground">
                  {profile.controllerType} · {profile.argbHeaders ?? '—'}x
                  ARGB 5V · {profile.rgb12vHeaders ?? '—'}x RGB 12V ·
                  onboard zones{' '}
                  {profile.onboardZones !== null && profile.onboardZones >= 0
                    ? profile.onboardZones
                    : 'NOT VERIFIED'}
                </span>
                <span className="text-[13px] text-muted-foreground">
                  {profile.protocol}
                </span>
              </div>
              <span className="rounded-full border border-border bg-secondary px-3 py-1 text-xs font-medium text-muted-foreground">
                {profile.status}
              </span>
            </li>
          ))}
        </ul>
      </Card>
    )}

    {adapters.length > 0 && (
      <Card aria-labelledby="adapters-title" className="flex flex-col gap-4">
        <h2 id="adapters-title" className="text-[22px] font-bold">
          Vendor adapters
        </h2>
        <ul className="flex flex-col divide-y divide-border">
          {adapters.map((adapter) => (
            <li
              key={adapter.id}
              className="flex flex-wrap items-center justify-between gap-3 py-4"
            >
              <div className="flex flex-col">
                <span className="font-medium">
                  {adapter.vendor} · {adapter.ecosystem}
                </span>
                <span className="text-[13px] text-muted-foreground">
                  {adapter.note}
                </span>
              </div>
              <span
                className={cn(
                  'rounded-full border px-3 py-1 text-xs font-medium',
                  adapter.controllable
                    ? 'border-success/40 bg-success/10 text-success'
                    : 'border-border bg-secondary text-muted-foreground',
                )}
              >
                {adapter.status}
              </span>
            </li>
          ))}
        </ul>
      </Card>
    )}

    <DiagnosticsCard />
    </div>
  );
}

type DiagnosticSection = { title: string; result: DiagnosticResult };

/**
 * Real diagnostics: asks the Neuro Engine for status, conflicts and
 * capabilities (protocol 1.1) and shows exactly what it answers.
 * Runs only when asked — no polling. Release ownership drops the
 * backend's local selection state; it sends no lighting command.
 */
function DiagnosticsCard() {
  const [sections, setSections] = useState<DiagnosticSection[] | null>(null);
  const [running, setRunning] = useState(false);
  const [releaseArmed, setReleaseArmed] = useState(false);
  const [releaseMessage, setReleaseMessage] = useState<string | null>(null);

  const run = useCallback(async () => {
    setRunning(true);
    const [status, conflicts, capabilities] = await Promise.all([
      getStatusBackend(),
      getConflictsBackend(),
      getCapabilitiesBackend(),
    ]);
    setSections([
      { title: 'Engine status', result: status },
      { title: 'Conflicts', result: conflicts },
      { title: 'Capabilities', result: capabilities },
    ]);
    setRunning(false);
  }, []);

  const release = useCallback(async () => {
    if (!releaseArmed) {
      setReleaseArmed(true);
      setReleaseMessage(
        'Release lighting ownership? The Neuro Engine forgets its channel selection. No lighting command is sent. Click again to confirm.',
      );
      return;
    }
    setReleaseArmed(false);
    const result = await releaseOwnershipBackend();
    setReleaseMessage(
      result.ok
        ? 'Ownership released. Re-detect or apply again to take control back.'
        : (result.error ?? 'Could not release ownership.'),
    );
  }, [releaseArmed]);

  return (
    <Card aria-labelledby="diagnostics-title" className="flex flex-col gap-4">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <h2 id="diagnostics-title" className="text-[22px] font-bold">
          Diagnostics
        </h2>
        <div className="flex flex-wrap gap-2">
          <button
            type="button"
            onClick={() => void run()}
            disabled={running}
            className={secondaryButtonClass}
          >
            <RefreshCw
              aria-hidden
              className={cn('h-4 w-4 text-primary', running && 'animate-spin')}
            />
            {running ? 'Checking…' : 'Run diagnostics'}
          </button>
          <button
            type="button"
            onClick={() => void release()}
            className={secondaryButtonClass}
          >
            {releaseArmed ? 'Confirm release' : 'Release ownership'}
          </button>
        </div>
      </div>
      {releaseMessage && (
        <p role="status" className="text-sm leading-relaxed text-muted-foreground">
          {releaseMessage}
        </p>
      )}
      {sections === null ? (
        <p className="text-sm leading-relaxed text-muted-foreground">
          Ask the Neuro Engine for its live status, any vendor-app
          conflicts, and what it can actually control. Nothing runs in
          the background — this checks only when you click.
        </p>
      ) : (
        sections.map((section) => (
          <div key={section.title} className="flex flex-col gap-2">
            <h3 className="text-sm font-medium uppercase tracking-[0.14em] text-muted-foreground">
              {section.title}
            </h3>
            {section.result.ok && section.result.rows.length > 0 ? (
              <dl className="grid grid-cols-[minmax(0,1fr)_minmax(0,2fr)] gap-x-6 gap-y-1.5 font-mono text-[13px]">
                {section.result.rows.map((row) => (
                  <div key={row.label} className="contents">
                    <dt className="truncate text-muted-foreground" title={row.label}>
                      {row.label}
                    </dt>
                    <dd className="break-words">{row.value}</dd>
                  </div>
                ))}
              </dl>
            ) : (
              <p className="text-sm leading-relaxed text-muted-foreground">
                {section.result.ok
                  ? 'The Neuro Engine answered without reporting any fields.'
                  : (section.result.error ?? 'No answer from the Neuro Engine.')}
              </p>
            )}
          </div>
        ))
      )}
    </Card>
  );
}

const SETTINGS: { id: keyof NrgbSettings; label: string; hint: string }[] = [
  { id: 'startup', label: 'Launch at startup', hint: 'Start N/RGB minimised when Windows boots.' },
  { id: 'restore', label: 'Restore last effect', hint: 'Re-apply your last lighting when N/RGB opens.' },
  { id: 'sleep', label: 'Lights off on sleep', hint: 'Turn synced zones off when the PC sleeps, back on at wake.' },
  { id: 'lowcpu', label: 'Low CPU mode', hint: 'Cap the preview animation to 15fps (from 30fps) to save power.' },
];

/** Saved profile -> studio state, mirroring the restore-on-open mapping. */
function lightingFromProfile(
  profile: SavedProfile,
  backendEffects: string[],
): LightingState {
  const effectId = EFFECTS.find(
    (effect) =>
      effect.id === profile.effect ||
      backendEffectName(effect.id, backendEffects) === profile.effect,
  )?.id;
  const stops = profile.colors
    .filter((c) => /^#[0-9a-fA-F]{6}$/.test(c))
    .map((c) => c.toLowerCase())
    .slice(0, 8);
  const clamp = (value: number | null, fallback: number) =>
    value === null ? fallback : Math.min(100, Math.max(0, Math.round(value)));
  return {
    ...INITIAL_LIGHTING,
    ...(stops.length >= 2
      ? {
          studioMode:
            effectId !== undefined && effectUsesGradient(effectId)
              ? ('effect' as const)
              : ('custom' as const),
          gradientStops: stops,
        }
      : {}),
    ...(effectId ? { effect: effectId } : {}),
    ...(profile.color && /^#[0-9a-fA-F]{6}$/.test(profile.color)
      ? { color: profile.color.toLowerCase() }
      : {}),
    brightness: clamp(profile.brightness, INITIAL_LIGHTING.brightness),
    speed: clamp(profile.speed, INITIAL_LIGHTING.speed),
    saturation: clamp(profile.saturation, INITIAL_LIGHTING.saturation),
    illumination: clamp(profile.illumination, INITIAL_LIGHTING.illumination),
  };
}

type ProfilesCardProps = {
  lighting?: LightingState;
  selectedChannels?: string[];
  backendEffects?: string[];
  /** Keeps dashboard synced-state honest after a profile apply. */
  onProfileApplied?: (lighting: LightingState, channels: string[]) => void;
};

/**
 * Real user profiles over the backend profile store (the same store
 * the automatic "last" profile uses). Save captures the current
 * studio state + selected channels; apply/delete report the
 * backend's actual answer, never an assumed success.
 */
function ProfilesCard({
  lighting,
  selectedChannels = [],
  backendEffects = [],
  onProfileApplied,
}: ProfilesCardProps) {
  const [profiles, setProfiles] = useState<string[] | null>(null);
  const [name, setName] = useState('');
  const [busy, setBusy] = useState<string | null>(null);
  const [confirmDelete, setConfirmDelete] = useState<string | null>(null);
  const [message, setMessage] = useState<string | null>(null);

  const refresh = useCallback(async () => {
    const result = await profileListBackend();
    if (result.ok) {
      setProfiles(result.profiles);
    } else {
      setProfiles([]);
      setMessage(result.error ?? 'Could not list profiles.');
    }
  }, []);

  useEffect(() => {
    void refresh();
  }, [refresh]);

  const save = useCallback(async () => {
    const trimmed = name.trim();
    if (!trimmed) {
      setMessage('Give the profile a name first.');
      return;
    }
    if (!lighting || selectedChannels.length === 0) {
      setMessage('Select at least one device before saving a profile.');
      return;
    }
    const custom = lighting.studioMode === 'custom';
    const effectName = custom
      ? 'custom'
      : backendEffectName(lighting.effect, backendEffects);
    if (effectName === null) {
      setMessage('This effect is not offered by the Neuro Engine, so it cannot be saved.');
      return;
    }
    setBusy('save');
    const gradient = custom || effectUsesGradient(lighting.effect);
    const result = await profileSaveBackend({
      name: trimmed,
      channels: selectedChannels,
      effect: effectName,
      ...(gradient
        ? { colors: lighting.gradientStops.slice(0, 8) }
        : { color: lighting.color }),
      brightness: lighting.brightness,
      speed: lighting.speed,
      saturation: lighting.saturation,
      illumination: lighting.illumination,
    });
    setBusy(null);
    if (result.ok) {
      setName('');
      setMessage(`Saved profile "${trimmed}".`);
      await refresh();
    } else {
      setMessage(result.error ?? 'Could not save profile.');
    }
  }, [name, lighting, selectedChannels, backendEffects, refresh]);

  const apply = useCallback(
    async (profileName: string) => {
      setBusy(profileName);
      const result = await profileApplyBackend(profileName);
      setBusy(null);
      if (result.ok) {
        if (result.profile && onProfileApplied) {
          onProfileApplied(
            lightingFromProfile(result.profile, backendEffects),
            result.appliedChannels,
          );
        }
        setMessage(
          `Applied "${profileName}" to ${result.appliedChannels.length} channel${
            result.appliedChannels.length === 1 ? '' : 's'
          }.`,
        );
      } else {
        setMessage(result.error ?? `Could not apply "${profileName}".`);
      }
    },
    [backendEffects, onProfileApplied],
  );

  const remove = useCallback(
    async (profileName: string) => {
      if (confirmDelete !== profileName) {
        setConfirmDelete(profileName);
        setMessage(`Delete profile "${profileName}"? Click Delete again to confirm.`);
        return;
      }
      setConfirmDelete(null);
      setBusy(profileName);
      const result = await profileDeleteBackend(profileName);
      setBusy(null);
      if (result.ok) {
        setMessage(`Deleted profile "${profileName}".`);
        await refresh();
      } else {
        setMessage(result.error ?? `Could not delete "${profileName}".`);
      }
    },
    [confirmDelete, refresh],
  );

  return (
    <Card aria-labelledby="profiles-card-title" className="flex flex-col gap-4">
      <h2 id="profiles-card-title" className="text-[22px] font-bold">
        Lighting profiles
      </h2>
      <div className="flex flex-wrap items-center gap-2">
        <label className="sr-only" htmlFor="profile-name">
          Profile name
        </label>
        <input
          id="profile-name"
          type="text"
          value={name}
          maxLength={48}
          placeholder="Profile name"
          onChange={(event) => setName(event.target.value)}
          onKeyDown={(event) => {
            if (event.key === 'Enter') void save();
          }}
          className="h-10 min-w-0 flex-1 rounded-lg border border-border bg-secondary px-3 text-sm text-foreground placeholder:text-muted-foreground focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
        />
        <button
          type="button"
          onClick={() => void save()}
          disabled={busy !== null}
          className={secondaryButtonClass}
        >
          {busy === 'save' ? 'Saving…' : 'Save current'}
        </button>
        <button
          type="button"
          onClick={() => void refresh()}
          disabled={busy !== null}
          className={secondaryButtonClass}
        >
          <RefreshCw aria-hidden className="h-4 w-4 text-primary" />
          Refresh
        </button>
      </div>
      <p className="text-[13px] leading-relaxed text-muted-foreground">
        Saves the current studio effect for the{' '}
        {selectedChannels.length} selected channel
        {selectedChannels.length === 1 ? '' : 's'}. The automatic
        &ldquo;last&rdquo; profile is what Restore last effect re-applies.
      </p>
      {message && (
        <p role="status" className="text-sm leading-relaxed text-muted-foreground">
          {message}
        </p>
      )}
      {profiles === null ? (
        <p className="py-2 text-sm text-muted-foreground">Loading profiles…</p>
      ) : profiles.length === 0 ? (
        <p className="py-2 text-sm leading-relaxed text-muted-foreground">
          No saved profiles yet. Set an effect in Lighting Studio, select
          your devices, then save it here.
        </p>
      ) : (
        <ul className="flex flex-col divide-y divide-border">
          {profiles.map((profileName) => (
            <li
              key={profileName}
              className="flex flex-wrap items-center justify-between gap-3 py-3"
            >
              <span className="min-w-0 truncate font-medium">
                {profileName}
                {profileName === 'last' && (
                  <span className="ml-2 text-[13px] font-normal text-muted-foreground">
                    automatic
                  </span>
                )}
              </span>
              <span className="flex gap-2">
                <button
                  type="button"
                  onClick={() => void apply(profileName)}
                  disabled={busy !== null}
                  className={secondaryButtonClass}
                >
                  {busy === profileName ? 'Working…' : 'Apply'}
                </button>
                <button
                  type="button"
                  onClick={() => void remove(profileName)}
                  disabled={busy !== null}
                  className={secondaryButtonClass}
                >
                  {confirmDelete === profileName ? 'Confirm delete' : 'Delete'}
                </button>
              </span>
            </li>
          ))}
        </ul>
      )}
    </Card>
  );
}

type SettingsPanelProps = {
  settings: NrgbSettings;
  /** True while a save is in flight — toggles wait for the real result. */
  saving: boolean;
  onToggle: (id: keyof NrgbSettings, checked: boolean) => void;
  /** Mouse/keyboard the Neuro Engine actually detected as present. */
  peripherals: PeripheralView[];
  /** Grouped peripheral channel selected (only when controllable). */
  peripheralsEnabled: boolean;
  onTogglePeripherals: () => void;
  /** Current studio state + selection, for saving profiles. */
  lighting?: LightingState;
  selectedChannels?: string[];
  backendEffects?: string[];
  onProfileApplied?: (lighting: LightingState, channels: string[]) => void;
};

function SettingsPanelInner({
  settings,
  saving,
  onToggle,
  peripherals,
  peripheralsEnabled,
  onTogglePeripherals,
  lighting,
  selectedChannels,
  backendEffects,
  onProfileApplied,
}: SettingsPanelProps) {
  return (
    <div className="flex flex-col gap-6">
    <Card aria-labelledby="settings-title" className="flex flex-col gap-2">
      <h2 id="settings-title" className="text-[22px] font-bold">
        Preferences
      </h2>
      <ul className="flex flex-col divide-y divide-border">
        {SETTINGS.map((setting) => (
          <li key={setting.id} className="flex items-center justify-between gap-4 py-4">
            <div className="flex flex-col">
              <span className="font-medium">{setting.label}</span>
              <span className="text-[13px] leading-relaxed text-muted-foreground">
                {setting.hint}
              </span>
            </div>
            <Switch
              checked={settings[setting.id]}
              disabled={saving}
              onCheckedChange={(checked) => onToggle(setting.id, checked)}
              label={setting.label}
            />
          </li>
        ))}
      </ul>
    </Card>

    <ProfilesCard
      lighting={lighting}
      selectedChannels={selectedChannels}
      backendEffects={backendEffects}
      onProfileApplied={onProfileApplied}
    />

    <Card aria-labelledby="peripherals-title" className="flex flex-col gap-2">
      <h2 id="peripherals-title" className="text-[22px] font-bold">
        Mouse &amp; Keyboard
      </h2>
      {peripherals.length === 0 ? (
        <p className="py-4 text-sm leading-relaxed text-muted-foreground">
          No mouse or keyboard detected by the Neuro Engine yet.
        </p>
      ) : (
        <ul className="flex flex-col divide-y divide-border">
          {peripherals.map((peripheral) => {
            const Icon = peripheral.icon;
            return (
              <li key={peripheral.id} className="flex items-center gap-4 py-4">
                <Icon
                  aria-hidden
                  strokeWidth={1.5}
                  className={cn(
                    'h-8 w-8 shrink-0',
                    peripheral.controllable ? 'text-primary' : 'text-muted-foreground',
                  )}
                />
                <div className="flex min-w-0 flex-1 flex-col">
                  <span className="font-medium">{peripheral.name}</span>
                  <span className="text-[13px] leading-relaxed text-muted-foreground">
                    {peripheral.category === 'peripheral'
                      ? 'Peripheral'
                      : peripheral.category.charAt(0).toUpperCase() +
                        peripheral.category.slice(1)}{' '}
                    · {peripheral.note}
                  </span>
                </div>
                <span
                  className={cn(
                    'shrink-0 rounded-full border px-3 py-1 text-xs font-medium',
                    peripheral.controllable
                      ? 'border-success/40 bg-success/10 text-success'
                      : 'border-border bg-secondary text-muted-foreground',
                  )}
                >
                  {peripheral.statusLabel}
                </span>
                {peripheral.controllable && (
                  <Switch
                    checked={peripheralsEnabled}
                    onCheckedChange={onTogglePeripherals}
                    label={`Select ${peripheral.name}`}
                  />
                )}
              </li>
            );
          })}
        </ul>
      )}
    </Card>
    </div>
  );
}

function AboutPanelInner({
  version,
  firmware,
  controllerPresent,
}: {
  version: string;
  firmware: string | null;
  controllerPresent: boolean;
}) {
  return (
    <div className="flex flex-col gap-6">
    <Card className="flex flex-col items-start gap-4">
      <Logo className="text-5xl" />
      <p className="max-w-prose leading-relaxed text-muted-foreground text-pretty">
        N/RGB controls ASUS motherboard and ARGB header lighting from one quiet, fast control
        surface — ASUS motherboards only for now. RAM, mouse and keyboard are detected by the Neuro Engine and shown,
        and stay read-only until their control is verified. No vendor bloat, no background
        clutter.
      </p>
      <dl className="grid grid-cols-2 gap-x-8 gap-y-2 font-mono text-sm">
        <dt className="text-muted-foreground">Version</dt>
        <dd>{version}</dd>
        <dt className="text-muted-foreground">Support</dt>
        <dd>ASUS motherboards only</dd>
        <dt className="text-muted-foreground">Controller</dt>
        <dd>{controllerPresent ? (firmware ?? 'Detected') : 'Not detected'}</dd>
      </dl>
    </Card>

    <Card aria-labelledby="help-title" className="flex flex-col gap-4">
      <h2 id="help-title" className="text-[22px] font-bold">
        Help &amp; troubleshooting
      </h2>
      <ul className="flex flex-col divide-y divide-border">
        {[
          {
            title: 'Controller not detected',
            body: 'N/RGB drives ASUS motherboard ARGB (5V, 3-pin) headers only. Check the strip is on a 5V ARGB header — not a 12V RGB (4-pin) header — then use Retry detection on the dashboard banner.',
          },
          {
            title: 'Safe mode / vendor app conflict',
            body: 'Armoury Crate, Aura Sync or another lighting app can claim the controller first. Close it fully (including its background service), then run Diagnostics on the Compatibility page to see the conflict state the Neuro Engine reports.',
          },
          {
            title: 'Preview changed but lights did not',
            body: 'The preview shows your draft. Nothing reaches the hardware until you press Apply in Lighting Studio and the Neuro Engine confirms the channels — the caption says Synced only then.',
          },
          {
            title: 'Lights reset after restart or sleep',
            body: 'Turn on Restore last effect in Settings to re-apply your last confirmed lighting when N/RGB opens, and Lights off on sleep if you want synced zones dark while the PC sleeps.',
          },
          {
            title: 'RAM, mouse or keyboard are read-only',
            body: 'Detected-only hardware is shown with its real status and stays grey until its control path is physically verified. N/RGB never sends commands to unverified devices.',
          },
          {
            title: 'Save a look you like',
            body: 'Set the effect in Lighting Studio, select your devices, then save it under Lighting profiles in Settings. Applying a profile reports exactly which channels the Neuro Engine confirmed.',
          },
        ].map((item) => (
          <li key={item.title} className="flex flex-col gap-1 py-4">
            <span className="font-medium">{item.title}</span>
            <span className="text-sm leading-relaxed text-muted-foreground">
              {item.body}
            </span>
          </li>
        ))}
      </ul>
    </Card>
    </div>
  );
}
export const SyncCenter = memo(SyncCenterInner);
export const Compatibility = memo(CompatibilityInner);
export const SettingsPanel = memo(SettingsPanelInner);
export const AboutPanel = memo(AboutPanelInner);
