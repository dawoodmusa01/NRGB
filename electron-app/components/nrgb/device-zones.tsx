import { ChevronRight, Layers } from 'lucide-react';
import { cn } from '@/lib/utils';
import type { Zone } from '@/lib/nrgb-data';
import { Card, StatusDot } from './primitives';

type DeviceZonesProps = {
  zones: Zone[];
  onToggleZone: (channels: string[]) => void;
};

export function DeviceZones({ zones, onToggleZone }: DeviceZonesProps) {
  return (
    <Card aria-labelledby="zones-title" className="flex flex-col gap-4">
      <h2 id="zones-title" className="flex items-center gap-3 text-[22px] font-bold">
        <Layers aria-hidden className="h-5 w-5 text-primary" />
        Device Zones
      </h2>
      <ul className="flex flex-col gap-1">
        {zones.map((zone) => {
          const Icon = zone.icon;
          const rowClassName = cn(
            'group flex h-16 w-full items-center gap-4 rounded-lg px-3 text-left transition-colors duration-200 ease-out hover:bg-accent',
            !zone.controllable && 'opacity-70',
          );
          const rowContent = (
            <>
              <span className="flex h-9 w-9 shrink-0 items-center justify-center rounded-lg bg-secondary text-primary">
                <Icon aria-hidden strokeWidth={1.5} className="h-5 w-5" />
              </span>
              <div className="flex min-w-0 flex-1 flex-col">
                <span className="truncate text-base font-medium">{zone.name}</span>
                <span className="truncate text-[13px] text-muted-foreground" title={zone.detail}>
                  {zone.detail}
                </span>
              </div>
              <span className="flex items-center gap-2 text-[13px] text-muted-foreground">
                <StatusDot status={zone.status} />
                {zone.statusLabel}
              </span>
              <ChevronRight
                aria-hidden
                className="h-4 w-4 text-muted-foreground transition-transform duration-200 ease-out group-hover:translate-x-0.5"
              />
            </>
          );
          return (
            <li key={zone.id}>
              {zone.controllable && zone.channels.length > 0 ? (
                <button
                  type="button"
                  aria-pressed={zone.selected}
                  aria-label={`${zone.selected ? 'Deselect' : 'Select'} ${zone.name}`}
                  onClick={() => onToggleZone(zone.channels)}
                  className={cn(
                    rowClassName,
                    'focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring',
                  )}
                >
                  {rowContent}
                </button>
              ) : (
                <div className={rowClassName}>{rowContent}</div>
              )}
            </li>
          );
        })}
      </ul>
    </Card>
  );
}
