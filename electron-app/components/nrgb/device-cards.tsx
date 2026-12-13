import { ChevronRight } from 'lucide-react';
import { cn } from '@/lib/utils';
import type { Device } from '@/lib/nrgb-data';
import { StatusDot, Switch } from './primitives';

type DeviceCardsProps = {
  devices: Device[];
  onToggleDevice: (id: string) => void;
};

export function DeviceCards({ devices, onToggleDevice }: DeviceCardsProps) {
  return (
    <section aria-label="Devices" className="grid grid-cols-1 gap-4 sm:grid-cols-2 xl:grid-cols-4">
      {devices.map((device, index) => {
        const status = device.status;
        const Icon = device.icon;
        return (
          <article
            key={device.id}
            style={{ animationDelay: `${index * 80}ms` }}
            className={cn(
              'animate-fade-up group relative flex flex-col gap-3 overflow-hidden rounded-xl border border-border bg-card p-4 pl-5 shadow-card transition-all duration-300 ease-out',
              device.supported
                ? 'hover:-translate-y-1 hover:border-primary/60 hover:shadow-glow'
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
    </section>
  );
}
