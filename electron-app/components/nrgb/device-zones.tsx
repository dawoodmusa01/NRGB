'use client';

import { memo, useState } from 'react';
import { ChevronRight, Info, Layers } from 'lucide-react';
import { cn } from '@/lib/utils';
import type { Zone } from '@/lib/nrgb-data';
import { Card, StatusDot } from './primitives';

type DeviceZonesProps = {
  zones: Zone[];
  onToggleZone: (channels: string[]) => void;
};

function DeviceZonesInner({ zones, onToggleZone }: DeviceZonesProps) {
  const [infoOpenId, setInfoOpenId] = useState<string | null>(null);

  return (
    <Card aria-labelledby="zones-title" className="flex flex-col gap-4">
      <h2 id="zones-title" className="flex items-center gap-3 text-[22px] font-bold">
        <Layers aria-hidden className="h-5 w-5 text-primary" />
        Device Zones
      </h2>
      <ul className="flex flex-col gap-1">
        {zones.map((zone) => {
          const Icon = zone.icon;
          const infoOpen = infoOpenId === zone.id;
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
                className={cn(
                  'h-4 w-4 text-muted-foreground transition-transform duration-200 ease-out',
                  zone.controllable && 'group-hover:translate-x-0.5',
                )}
              />
            </>
          );
          const rowClassName =
            'group flex h-16 min-w-0 flex-1 items-center gap-4 rounded-lg px-3 text-left transition-colors duration-200 ease-out';
          return (
            <li key={zone.id} className="relative">
              <div
                className={cn(
                  'flex items-center',
                  zone.controllable ? '' : 'opacity-70',
                )}
              >
                {zone.controllable && zone.channels.length > 0 ? (
                  <button
                    type="button"
                    aria-pressed={zone.selected}
                    aria-label={`${zone.selected ? 'Deselect' : 'Select'} ${zone.name}`}
                    onClick={() => onToggleZone(zone.channels)}
                    className={cn(
                      rowClassName,
                      'hover:bg-accent focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring',
                    )}
                  >
                    {rowContent}
                  </button>
                ) : (
                  <div className={rowClassName}>{rowContent}</div>
                )}
                {zone.maxLeds !== null && zone.maxLeds !== undefined && (
                  <button
                    type="button"
                    aria-label={`LED limit for ${zone.name}`}
                    aria-expanded={infoOpen}
                    title={`Maximum ${zone.maxLeds} LEDs on this header`}
                    onClick={() => setInfoOpenId(infoOpen ? null : zone.id)}
                    onMouseEnter={() => setInfoOpenId(zone.id)}
                    onMouseLeave={() => setInfoOpenId(null)}
                    onFocus={() => setInfoOpenId(zone.id)}
                    onBlur={() => setInfoOpenId(null)}
                    className="mr-2 flex h-7 w-7 shrink-0 items-center justify-center rounded-full text-muted-foreground transition-all duration-200 ease-out hover:bg-accent hover:text-primary focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
                  >
                    <Info aria-hidden className="h-4 w-4" />
                  </button>
                )}
              </div>
              {infoOpen && zone.maxLeds !== null && zone.maxLeds !== undefined && (
                <p
                  role="tooltip"
                  className="absolute right-2 top-full z-10 -mt-1 rounded-lg border border-border bg-popover px-3 py-2 text-[13px] text-popover-foreground shadow-card"
                >
                  Maximum {zone.maxLeds} LEDs on this header
                </p>
              )}
            </li>
          );
        })}
      </ul>
    </Card>
  );
}

export const DeviceZones = memo(DeviceZonesInner);
