'use client';

import { memo, useCallback, useMemo, useRef, type CSSProperties } from 'react';
import {
  Check,
  Contrast,
  Droplets,
  Gauge,
  Plus,
  Sun,
  WandSparkles,
  X,
  type LucideIcon,
} from 'lucide-react';
import { cn } from '@/lib/utils';
import {
  GRADIENT_PRESETS,
  SWATCHES,
  adjustColour,
  effectControls,
  effectiveColour,
  effectiveGradientStops,
  type EffectId,
  type LightingState,
} from '@/lib/nrgb-data';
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

const RangeControl = memo(function RangeControl({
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
});

const MAX_STOPS = 8;
const MIN_STOPS = 2;

function LightingStudioInner({
  lighting,
  onChange,
  availableEffects,
  selectedCount,
  applying,
  applyMessage,
  onApply,
}: LightingStudioProps) {
  const custom = lighting.studioMode === 'custom';
  const controls = effectControls(lighting.effect, lighting.studioMode);
  const canApply = lighting.enabled && !applying && selectedCount > 0;
  const previewStops = effectiveGradientStops(lighting);
  const previewColour = effectiveColour(lighting);

  // Stable handlers (latest onChange via ref) so the memoized
  // RangeControls/EffectSelect actually skip re-rendering when a
  // different slider moves — inline arrows defeated their memo.
  const onChangeRef = useRef(onChange);
  onChangeRef.current = onChange;
  const setEffect = useCallback(
    (effect: EffectId) => onChangeRef.current({ effect }),
    [],
  );
  const setSaturation = useCallback(
    (saturation: number) => onChangeRef.current({ saturation }),
    [],
  );
  const setIllumination = useCallback(
    (illumination: number) => onChangeRef.current({ illumination }),
    [],
  );
  const setBrightness = useCallback(
    (brightness: number) => onChangeRef.current({ brightness }),
    [],
  );
  const setSpeed = useCallback(
    (speed: number) => onChangeRef.current({ speed }),
    [],
  );

  // Swatch/preset colours only change with saturation/illumination.
  const swatchColours = useMemo(
    () =>
      SWATCHES.map((swatch) =>
        adjustColour(swatch.value, lighting.saturation, lighting.illumination),
      ),
    [lighting.saturation, lighting.illumination],
  );
  const presetGradients = useMemo(
    () =>
      GRADIENT_PRESETS.map((preset) =>
        preset.stops
          .map((stop) =>
            adjustColour(stop, lighting.saturation, lighting.illumination),
          )
          .join(', '),
      ),
    [lighting.saturation, lighting.illumination],
  );

  const setStop = (index: number, value: string) => {
    const stops = [...lighting.gradientStops];
    stops[index] = value;
    onChange({ gradientStops: stops });
  };
  const addStop = () => {
    if (lighting.gradientStops.length >= MAX_STOPS) return;
    const last = lighting.gradientStops[lighting.gradientStops.length - 1] ?? '#a020f0';
    onChange({ gradientStops: [...lighting.gradientStops, last] });
  };
  const removeStop = (index: number) => {
    if (lighting.gradientStops.length <= MIN_STOPS) return;
    onChange({
      gradientStops: lighting.gradientStops.filter((_, i) => i !== index),
    });
  };

  return (
    <Card aria-labelledby="studio-title" className="flex flex-col gap-6">
      <h2 id="studio-title" className="flex items-center gap-3 text-[22px] font-bold">
        <WandSparkles aria-hidden className="h-5 w-5 text-primary" />
        Lighting Studio
      </h2>

      <div
        role="tablist"
        aria-label="Studio mode"
        className="grid grid-cols-2 gap-1 rounded-lg border border-border bg-secondary p-1"
      >
        {(
          [
            { id: 'effect', label: 'Preset effect' },
            { id: 'custom', label: 'Custom gradient' },
          ] as const
        ).map((tab) => (
          <button
            key={tab.id}
            type="button"
            role="tab"
            aria-selected={lighting.studioMode === tab.id}
            onClick={() => onChange({ studioMode: tab.id })}
            className={cn(
              'h-9 rounded-md text-sm transition-all duration-200 ease-out focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring',
              lighting.studioMode === tab.id
                ? 'bg-gradient-to-r from-primary to-primary-strong font-medium text-primary-foreground shadow-glow'
                : 'text-muted-foreground hover:text-foreground',
            )}
          >
            {tab.label}
          </button>
        ))}
      </div>

      {!custom && (
        <div className="flex flex-col gap-2">
          <span id="effect-label" className="text-sm font-medium">
            Effect
          </span>
          <EffectSelect
            labelId="effect-label"
            value={lighting.effect}
            onChange={setEffect}
            available={availableEffects}
          />
        </div>
      )}

      {controls.showGradient ? (
        <fieldset className="flex flex-col gap-3">
          <legend className="mb-3 flex w-full items-center justify-between text-sm font-medium">
            Gradient stops
            <span className="text-xs font-normal text-muted-foreground">
              {lighting.gradientStops.length} of {MAX_STOPS} colours
            </span>
          </legend>
          <div
            aria-hidden
            className="h-4 rounded-full border border-border"
            style={{
              background: `linear-gradient(to right, ${previewStops.join(', ')})`,
            }}
          />
          <ul className="flex flex-col gap-2">
            {lighting.gradientStops.map((stop, index) => (
              <li key={index} className="flex items-center gap-3">
                <label
                  className="relative h-8 w-8 shrink-0 cursor-pointer overflow-hidden rounded-full ring-offset-2 ring-offset-card transition-transform duration-200 ease-out hover:scale-110 focus-within:ring-2 focus-within:ring-ring"
                  style={{ backgroundColor: previewStops[index] ?? stop }}
                  title={`Stop ${index + 1}: ${previewStops[index] ?? stop}`}
                >
                  <span className="sr-only">Gradient stop {index + 1} colour</span>
                  <input
                    type="color"
                    value={stop}
                    onChange={(event) => setStop(index, event.target.value)}
                    className="absolute inset-0 cursor-pointer opacity-0"
                  />
                </label>
                <span className="flex-1 font-mono text-sm uppercase text-muted-foreground">
                  {previewStops[index] ?? stop}
                </span>
                <button
                  type="button"
                  onClick={() => removeStop(index)}
                  disabled={lighting.gradientStops.length <= MIN_STOPS}
                  aria-label={`Remove gradient stop ${index + 1}`}
                  className="flex h-8 w-8 items-center justify-center rounded-lg border border-border text-muted-foreground transition-all duration-200 ease-out hover:border-primary/60 hover:text-foreground focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring disabled:cursor-not-allowed disabled:opacity-40"
                >
                  <X aria-hidden className="h-4 w-4" />
                </button>
              </li>
            ))}
          </ul>
          <div className="flex flex-wrap items-center gap-2">
            <button
              type="button"
              onClick={addStop}
              disabled={lighting.gradientStops.length >= MAX_STOPS}
              className="flex h-9 items-center gap-2 rounded-lg border border-border px-3 text-sm transition-all duration-200 ease-out hover:border-primary/60 hover:bg-accent focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring disabled:cursor-not-allowed disabled:opacity-50"
            >
              <Plus aria-hidden className="h-4 w-4 text-primary" />
              Add stop
            </button>
            {GRADIENT_PRESETS.map((preset, presetIndex) => (
              <button
                key={preset.name}
                type="button"
                onClick={() => onChange({ gradientStops: [...preset.stops] })}
                className="flex h-9 items-center gap-2 rounded-lg border border-border px-3 text-sm text-muted-foreground transition-all duration-200 ease-out hover:border-primary/60 hover:text-foreground focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
              >
                <span
                  aria-hidden
                  className="h-3 w-8 rounded-full"
                  style={{
                    background: `linear-gradient(to right, ${presetGradients[presetIndex]})`,
                  }}
                />
                {preset.name}
              </button>
            ))}
          </div>
        </fieldset>
      ) : controls.showSwatches ? (
        <fieldset className="flex flex-col gap-3">
          <legend className="mb-3 flex w-full items-center justify-between text-sm font-medium">
            Colour
          </legend>
          <div role="radiogroup" aria-label="Colour" className="flex flex-wrap items-center gap-3">
            {SWATCHES.map((swatch, swatchIndex) => {
              const selected = swatch.value === lighting.color;
              // Swatches show the effective colour (raw pick shaped
              // by saturation/illumination), never the raw value.
              const effective = swatchColours[swatchIndex];
              return (
                <button
                  key={swatch.value}
                  type="button"
                  role="radio"
                  aria-checked={selected}
                  aria-label={swatch.name}
                  title={`${swatch.name} ${effective}`}
                  onClick={() => onChange({ color: swatch.value })}
                  style={{ backgroundColor: effective }}
                  className={cn(
                    'h-8 w-8 rounded-full ring-offset-2 ring-offset-card transition-all duration-200 ease-out hover:scale-110 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring',
                    selected && 'ring-2 ring-foreground',
                  )}
                />
              );
            })}
            <label
              className="relative flex h-8 w-8 cursor-pointer items-center justify-center overflow-hidden rounded-full border border-dashed border-border text-muted-foreground transition-all duration-200 ease-out hover:scale-110 hover:border-primary/60 focus-within:ring-2 focus-within:ring-ring"
              title="Custom colour"
              style={
                SWATCHES.some((swatch) => swatch.value === lighting.color)
                  ? undefined
                  : { backgroundColor: previewColour }
              }
            >
              <span className="sr-only">Custom colour</span>
              <Plus aria-hidden className="h-4 w-4" />
              <input
                type="color"
                value={lighting.color}
                onChange={(event) => onChange({ color: event.target.value })}
                className="absolute inset-0 cursor-pointer opacity-0"
              />
            </label>
            <span className="font-mono text-sm uppercase text-muted-foreground">
              {previewColour}
            </span>
          </div>
        </fieldset>
      ) : (
        <p className="-mt-2 text-xs leading-relaxed text-muted-foreground">
          This effect generates its own colours — saturation and
          illumination below still shape them.
        </p>
      )}

      <RangeControl
        id="saturation"
        label="Saturation"
        icon={Droplets}
        value={lighting.saturation}
        onChange={setSaturation}
      />
      <RangeControl
        id="illumination"
        label="Illumination"
        icon={Contrast}
        value={lighting.illumination}
        onChange={setIllumination}
      />

      <RangeControl
        id="brightness"
        label="Brightness"
        icon={Sun}
        value={lighting.brightness}
        onChange={setBrightness}
      />
      {controls.showSpeed && (
        <RangeControl
          id="speed"
          label="Speed"
          icon={Gauge}
          value={lighting.speed}
          onChange={setSpeed}
        />
      )}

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
              (selectedCount === 0
                ? 'Select a device first'
                : !lighting.enabled
                  ? 'Lighting is disabled'
                  : custom
                    ? 'Apply custom gradient'
                    : controls.showGradient
                      ? 'Apply gradient effect'
                      : 'Apply to devices'))}
        </span>
      </button>
      <p aria-live="polite" className="sr-only">
        {applyMessage ?? ''}
      </p>
    </Card>
  );
}

export const LightingStudio = memo(LightingStudioInner);
