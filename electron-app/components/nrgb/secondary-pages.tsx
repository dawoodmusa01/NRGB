import { RefreshCw } from 'lucide-react';
import { cn } from '@/lib/utils';
import type { CompatRow, Device } from '@/lib/nrgb-data';
import type { NrgbSettings } from '@/lib/nrgb-backend';
import { Card, Logo, StatusDot, Switch } from './primitives';

type DeviceListProps = {
  devices: Device[];
  onToggleDevice: (id: string) => void;
  onSyncAll: () => void;
};

export function SyncCenter({ devices, onToggleDevice, onSyncAll }: DeviceListProps) {
  return (
    <Card aria-labelledby="sync-title" className="flex flex-col gap-4">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <h2 id="sync-title" className="text-[22px] font-bold">
          Lighting devices
        </h2>
        <button
          type="button"
          onClick={onSyncAll}
          className="flex h-10 items-center gap-2 rounded-lg border border-border px-4 text-sm transition-all duration-200 ease-out hover:border-primary/60 hover:bg-accent focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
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

export function Compatibility({ rows }: { rows: CompatRow[] }) {
  return (
    <Card aria-labelledby="compat-title" className="flex flex-col gap-4">
      <h2 id="compat-title" className="text-[22px] font-bold">
        Detected hardware
      </h2>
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
    </Card>
  );
}

const SETTINGS: { id: keyof NrgbSettings; label: string; hint: string }[] = [
  { id: 'startup', label: 'Launch at startup', hint: 'Start N/RGB minimised when Windows boots.' },
  { id: 'restore', label: 'Restore last effect', hint: 'Re-apply your lighting after a restart.' },
  { id: 'sleep', label: 'Lights off on sleep', hint: 'Turn every zone off when the PC sleeps.' },
  { id: 'lowcpu', label: 'Low CPU mode', hint: 'Cap effect updates to 30fps to save power.' },
];

type SettingsPanelProps = {
  settings: NrgbSettings;
  /** True while a save is in flight — toggles wait for the real result. */
  saving: boolean;
  onToggle: (id: keyof NrgbSettings, checked: boolean) => void;
};

export function SettingsPanel({ settings, saving, onToggle }: SettingsPanelProps) {
  return (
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
  );
}

export function AboutPanel({
  version,
  firmware,
  controllerPresent,
}: {
  version: string;
  firmware: string | null;
  controllerPresent: boolean;
}) {
  return (
    <Card className="flex flex-col items-start gap-4">
      <Logo className="text-5xl" />
      <p className="max-w-prose leading-relaxed text-muted-foreground text-pretty">
        N/RGB controls ASUS motherboard and ARGB header lighting from one quiet, fast control
        surface — ASUS motherboards only for now. RAM and peripherals are detected and shown,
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
  );
}
