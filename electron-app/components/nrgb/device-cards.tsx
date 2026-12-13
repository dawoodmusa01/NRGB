import { memo } from 'react';
import { ChevronRight } from 'lucide-react';
import { cn } from '@/lib/utils';
import type { Device, PeripheralView } from '@/lib/nrgb-data';
import { StatusDot, Switch } from './primitives';
import { PeripheralHub } from './peripheral-hub';

type DeviceCardsProps = {
  devices: Device[];
  onToggleDevice: (id: string) => void;
  /** Present keyboard/mouse/headphones for the hub card. */
  peripherals: PeripheralView[];
  /** Grouped 'peripherals' channel: selected / confirmed synced. */
  peripheralSync: { selected: boolean; applied: boolean };
  /** Select the peripheral channel, open the Lighting Studio. */
  onOpenStudio: () => void;
  onApplyPeripheral: (peripheral: PeripheralView) => void;
};

function DeviceCardsInner({
  devices,
  onToggleDevice,
  peripherals,
  peripheralSync,
  onOpenStudio,
  onApplyPeripheral,
}: DeviceCardsProps) {
  // The Peripherals card is the expandable hub now, full width
  // under the three hardware cards so its list has room to breathe.
  const cards = devices.filter((device) => device.id !== 'peripherals');
  const peripheralDevice = devices.find((device) => device.id === 'peripherals');

  return (
    <section aria-label="Devices" className="flex flex-col gap-4">
      <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 xl:grid-cols-3">
        {cards.map((device, index) => {
          const status = device.status;
          const Icon = device.icon;
          return (
            <article
              key={device.id}
              style={{ animationDelay: `${index * 80}ms` }}
              onClick={device.supported ? () => onToggleDevice(device.id) : undefined}
              className={cn(
                'animate-fade-up group relative flex flex-col gap-3 overflow-hidden rounded-xl border border-border bg-card p-4 pl-5 shadow-card transition-all duration-300 ease-out',
                device.supported
                  ? 'cursor-pointer hover:-translate-y-1 hover:border-primary/60 hover:shadow-glow'
                  : 'opacity-70',
              )}
            >
              <span
                aria-hidden
                className={cn(
                  'absolute inset-y-0 left-0 w-[3px] transition-colors duration-300',
                  status === 'active' ? 'bg-primary' : 'bg-border',
                )}
              />
              <div className="flex items-start justify-between gap-3">
                <Icon
                  aria-hidden
                  strokeWidth={1.5}
                  className={cn(
                    'h-10 w-10',
                    device.supported ? 'text-primary' : 'text-muted-foreground',
                  )}
                />
                <Switch
                  checked={device.enabled}
                  disabled={!device.supported}
                  onCheckedChange={() => onToggleDevice(device.id)}
                  label={`${device.name} lighting`}
                />
              </div>
              <div className="flex flex-col gap-0.5">
                <h3 className="text-[17px] font-bold">{device.name}</h3>
                <p className="truncate text-[13px] text-muted-foreground" title={device.subtitle}>
                  {device.subtitle}
                </p>
              </div>
              <div className="flex items-center justify-between">
                <span className="flex items-center gap-2 text-[13px]">
                  <StatusDot status={status} />
                  <span
                    className={status === 'active' ? 'text-foreground' : 'text-muted-foreground'}
                  >
                    {device.statusLabel}
                  </span>
                </span>
                <ChevronRight
                  aria-hidden
                  className="h-4 w-4 text-muted-foreground transition-transform duration-200 ease-out group-hover:translate-x-0.5"
                />
              </div>
            </article>
          );
        })}
      </div>
      <PeripheralHub
        peripherals={peripherals}
        controllable={peripheralDevice?.supported ?? false}
        syncSelected={peripheralSync.selected}
        syncApplied={peripheralSync.applied}
        onToggleSync={() => onToggleDevice('peripherals')}
        onOpenStudio={onOpenStudio}
        onApplyPeripheral={onApplyPeripheral}
        animationDelay={cards.length * 80}
      />
    </section>
  );
}

export const DeviceCards = memo(DeviceCardsInner);
