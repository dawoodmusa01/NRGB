'use client';

import type { CSSProperties } from 'react';
import { Check, Gauge, Sun, WandSparkles, type LucideIcon } from 'lucide-react';
import { cn } from '@/lib/utils';
import { SWATCHES, type EffectId, type LightingState } from '@/lib/nrgb-data';
import { Card } from './primitives';
import { EffectSelect } from './effect-select';

type LightingStudioProps = {
  lighting: LightingState;
  onChange: (patch: Partial<LightingState>) => void;
  availableEffects: EffectId[];
  /** Channels currently selected for the next apply. */
  selectedCount: number;
  applying: boolean;
  /** Short result of the last apply attempt, shown on the button. */
  applyMessage: string | null;
  onApply: () => void;
};

function RangeControl({
  id,
  label,
  icon: Icon,
  value,
  onChange,
}: {
  id: string;
  label: string;
  icon: LucideIcon;
  value: number;
  onChange: (value: number) => void;
}) {
  return (
    <div className="flex flex-col gap-3">
      <div className="flex items-center justify-between">
        <label htmlFor={id} className="flex items-center gap-2 text-sm font-medium">
          <Icon aria-hidden className="h-[18px] w-[18px] text-primary" />
          {label}
        </label>
        <span className="font-mono text-sm tabular-nums text-muted-foreground">{value}%</span>
      </div>
      <input
        id={id}
        type="range"
        min={0}
        max={100}
        value={value}
        onChange={(event) => onChange(Number(event.target.value))}
        className="nrgb-range"
        style={{ '--val': `${value}%` } as CSSProperties}
      />
    </div>
  );
}

export function LightingStudio({
  lighting,
  onChange,
  availableEffects,
  selectedCount,
  applying,
  applyMessage,
  onApply,
}: LightingStudioProps) {
  const usesColour = lighting.effect === 'static' || lighting.effect === 'breathing';
  const canApply = lighting.enabled && !applying && selectedCount > 0;

  return (
    <Card aria-labelledby="studio-title" className="flex flex-col gap-6">
      <h2 id="studio-title" className="flex items-center gap-3 text-[22px] font-bold">
        <WandSparkles aria-hidden className="h-5 w-5 text-primary" />
        Lighting Studio
      </h2>

      <div className="flex flex-col gap-2">
        <span id="effect-label" className="text-sm font-medium">
          Effect
        </span>
        <EffectSelect
          labelId="effect-label"
          value={lighting.effect}
          onChange={(effect) => onChange({ effect })}
          available={availableEffects}
        />
      </div>

      <fieldset className="flex flex-col gap-3">
        <legend className="mb-3 flex w-full items-center justify-between text-sm font-medium">
          Colour
          {!usesColour && (
            <span className="text-xs font-normal text-muted-foreground">
              Used by Static and Breathing
            </span>
          )}
        </legend>
        <div role="radiogroup" aria-label="Colour" className="flex flex-wrap gap-3">
          {SWATCHES.map((swatch) => {
            const selected = swatch.value === lighting.color;
            return (
              <button
                key={swatch.value}
                type="button"
                role="radio"
                aria-checked={selected}
                aria-label={swatch.name}
                onClick={() => onChange({ color: swatch.value })}
                style={{ backgroundColor: swatch.value }}
                className={cn(
                  'h-8 w-8 rounded-full ring-offset-2 ring-offset-card transition-all duration-200 ease-out hover:scale-110 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring',
                  selected && 'ring-2 ring-foreground',
                )}
              />
            );
          })}
        </div>
      </fieldset>

      <RangeControl
        id="brightness"
        label="Brightness"
        icon={Sun}
        value={lighting.brightness}
        onChange={(brightness) => onChange({ brightness })}
      />
      <RangeControl
        id="speed"
        label="Speed"
        icon={Gauge}
        value={lighting.speed}
        onChange={(speed) => onChange({ speed })}
      />

      <button
        type="button"
        onClick={onApply}
        disabled={!canApply}
        className="flex h-12 items-center justify-center gap-2 rounded-lg bg-gradient-to-r from-primary to-primary-strong font-medium text-primary-foreground transition-all duration-200 ease-out hover:shadow-glow hover:brightness-110 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring focus-visible:ring-offset-2 focus-visible:ring-offset-card active:scale-[0.98] disabled:cursor-not-allowed disabled:opacity-50 disabled:hover:shadow-none disabled:hover:brightness-100"
      >
        <Check aria-hidden className="h-5 w-5 shrink-0" />
        <span className="truncate">
          {applying
            ? 'Applying…'
            : (applyMessage ??
              (selectedCount === 0 ? 'Select a device first' : 'Apply to devices'))}
        </span>
      </button>
      <p aria-live="polite" className="sr-only">
        {applyMessage ?? ''}
      </p>
    </Card>
  );
}
