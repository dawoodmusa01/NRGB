'use client';

import { memo, useEffect, useState, type CSSProperties } from 'react';
import { Activity } from 'lucide-react';
import { cn } from '@/lib/utils';
import {
  effectLabel,
  effectUsesGradient,
  effectiveColour,
  effectiveGradientStops,
  type LightingState,
} from '@/lib/nrgb-data';
import { Card } from './primitives';

const LED_COUNT = 36;

/** Hidden/minimised window: freeze preview paint work entirely. */
function usePageVisible(): boolean {
  const [pageVisible, setPageVisible] = useState(true);
  useEffect(() => {
    const update = () => setPageVisible(document.visibilityState === 'visible');
    update();
    document.addEventListener('visibilitychange', update);
    return () => document.removeEventListener('visibilitychange', update);
  }, []);
  return pageVisible;
}

/**
 * Preview period from the backend speed mapping
 * (cycles/sec = 0.02 + (speed/100)^1.5 * 0.48), so the preview
 * moves at the same gentle rate the streamed frames do.
 */
function previewDurationSeconds(speed: number): number {
  const cyclesPerSecond = 0.02 + Math.pow(speed / 100, 1.5) * 0.48;
  return 1 / cyclesPerSecond;
}

/**
 * Saturation/illumination as a CSS filter for the effects that
 * generate their own colours (Rainbow / Spectrum / Wave). Colour-
 * driven effects already carry the transform in their effective
 * colour, so filtering them again would double-apply it.
 */
function generatedColourFilter(lighting: LightingState): string {
  const illum = lighting.illumination;
  const illumFactor =
    illum <= 50 ? 0.3 + 0.7 * (illum / 50) : 1 + ((illum - 50) / 50) * 0.55;
  const brightnessFactor = 0.3 + (lighting.brightness / 100) * 0.7;
  return `brightness(${(brightnessFactor * illumFactor).toFixed(3)}) saturate(${lighting.saturation}%)`;
}

function LedRow({
  ledClass,
  reflected,
  ledStyle,
  gradientStops,
  multiColour,
}: {
  ledClass: string;
  reflected?: boolean;
  ledStyle?: CSSProperties;
  gradientStops?: string[];
  multiColour?: boolean;
}) {
  return (
    <div
      aria-hidden
      className={cn(
        'grid justify-between gap-0.5 md:gap-1.5',
        reflected && 'led-reflection',
      )}
      style={{
        gridTemplateColumns: `repeat(${LED_COUNT}, minmax(0, 18px))`,
      }}
    >
      {Array.from({ length: LED_COUNT }, (_, i) => {
        // Gradient effects: each LED takes its slice of the gradient
        // (Custom / Custom Rainbow), or a solid block of one stop
        // (Multi-colour), from the same effective stops the preview
        // promises and the backend renders from the raw stops.
        let customStyle: CSSProperties | undefined;
        if (gradientStops && multiColour) {
          const stop =
            gradientStops[
              Math.min(
                gradientStops.length - 1,
                Math.floor((i / LED_COUNT) * gradientStops.length),
              )
            ];
          customStyle = {
            background: stop,
            boxShadow: `0 0 12px ${stop}66`,
          };
        } else if (gradientStops) {
          customStyle = {
            background: `linear-gradient(to right, ${gradientStops.join(', ')})`,
            backgroundSize: `${LED_COUNT * 100}% 100%`,
            backgroundPosition: `${(i / Math.max(1, LED_COUNT - 1)) * 100}% 0`,
            boxShadow: '0 0 12px rgb(139 92 246 / 0.45)',
          };
        }
        return (
          <span
            key={i}
            className={cn('led aspect-square w-full rounded-sm', ledClass)}
            style={{ '--i': i, ...ledStyle, ...customStyle } as CSSProperties}
          />
        );
      })}
    </div>
  );
}

type LedPreviewProps = {
  lighting: LightingState;
  /** Cap the preview animation harder (Low CPU mode). */
  lowCpu?: boolean;
  /** Channels selected for the next apply (caption truth). */
  selectedCount?: number;
  /** Draft matches the applied snapshot on every selected channel. */
  synced?: boolean;
};

function LedPreviewInner({
  lighting,
  lowCpu = false,
  selectedCount = 0,
  synced = false,
}: LedPreviewProps) {
  const { enabled, effect, brightness, speed } = lighting;
  const custom = lighting.studioMode === 'custom';
  const gradientEffect = !custom && effectUsesGradient(effect);
  const label = effectLabel(lighting);
  const durationSeconds = previewDurationSeconds(speed);
  const paused = !usePageVisible();

  // steps() quantizes the CSS animation so it repaints ~30 times a
  // second (15 in Low CPU mode) instead of every frame.
  const fps = lowCpu ? 15 : 30;
  const capStyle: CSSProperties = {
    animationTimingFunction: `steps(${Math.max(1, Math.round(durationSeconds * fps))})`,
    ...(paused ? { animationPlayState: 'paused' as const } : {}),
  };
  const generated =
    !custom && (effect === 'rainbow' || effect === 'cycle' || effect === 'wave');
  const stageStyle = {
    '--led-duration': `${durationSeconds.toFixed(2)}s`,
    '--led-brightness': (0.3 + (brightness / 100) * 0.7).toFixed(2),
    '--led-color': effectiveColour(lighting),
    ...(generated && enabled ? { filter: generatedColourFilter(lighting) } : {}),
    ...capStyle,
  } as CSSProperties;
  const ledClass = !enabled
    ? 'led-off'
    : custom
      ? 'led-custom'
      : `led-${effect}`;
  const gradientStops =
    enabled && (custom || gradientEffect)
      ? effectiveGradientStops(lighting)
      : undefined;
  const captionState = !enabled
    ? 'Paused'
    : synced
      ? 'Synced'
      : selectedCount > 0
        ? `${selectedCount} selected`
        : 'No device selected';

  return (
    <Card aria-labelledby="live-preview-title" className="flex flex-col gap-5">
      <div className="flex items-center justify-between gap-4">
        <h2
          id="live-preview-title"
          className="flex items-center gap-2 text-[13px] font-medium uppercase tracking-[0.18em] text-muted-foreground"
        >
          <Activity
            className={cn(
              'h-4 w-4',
              enabled && !paused ? 'animate-pulse text-primary' : 'text-muted-foreground',
            )}
            aria-hidden
          />
          Live lighting preview
        </h2>
        <p className="font-mono text-xs text-muted-foreground">
          Preview · {label} · {captionState}
          <span className="sr-only">
            {enabled
              ? `, brightness ${brightness}%, speed ${speed}%`
              : ', lighting is disabled'}
          </span>
        </p>
      </div>

      <div
        className="led-stage flex flex-col gap-2 py-2"
        data-enabled={enabled}
        data-effect={custom ? 'custom' : effect}
        data-paused={paused}
        style={stageStyle}
      >
        <LedRow
          ledClass={ledClass}
          ledStyle={capStyle}
          gradientStops={gradientStops}
          multiColour={effect === 'multi-colour' && !custom}
        />
        <LedRow
          ledClass={ledClass}
          reflected
          ledStyle={capStyle}
          gradientStops={gradientStops}
          multiColour={effect === 'multi-colour' && !custom}
        />
      </div>
    </Card>
  );
}

export const LedPreview = memo(LedPreviewInner);

type SidebarPreviewProps = {
  lighting: LightingState;
  lowCpu?: boolean;
  selectedCount: number;
  synced: boolean;
};

/**
 * Animated preview in the sidebar's old static RGB box footprint,
 * above Sync Status. CSS-only, steps()-capped, paused when the
 * window is hidden, and honest: it shows the draft (pre-Apply)
 * effect, captioned just below the box as "Preview of <effect>".
 * Each effect has its own shape: Wave flows as a wave, Spectrum
 * Cycle is a rotating ring, Static is solid, Breathing pulses,
 * gradients flow, Multi-colour steps in solid blocks.
 */
function SidebarPreviewInner({
  lighting,
  lowCpu = false,
}: SidebarPreviewProps) {
  const { enabled, effect } = lighting;
  const custom = lighting.studioMode === 'custom';
  const paused = !usePageVisible();
  const durationSeconds = previewDurationSeconds(lighting.speed);
  const fps = lowCpu ? 15 : 30;
  const capStyle: CSSProperties = {
    animationTimingFunction: `steps(${Math.max(1, Math.round(durationSeconds * fps))})`,
    ...(paused ? { animationPlayState: 'paused' as const } : {}),
  };
  const stops = effectiveGradientStops(lighting);
  const colour = effectiveColour(lighting);
  const generated =
    !custom && (effect === 'rainbow' || effect === 'cycle' || effect === 'wave');
  const stageFilter = !enabled
    ? undefined
    : generated
      ? generatedColourFilter(lighting)
      : `brightness(${(0.3 + (lighting.brightness / 100) * 0.7).toFixed(3)})`;
  const label = effectLabel(lighting);

  let visual: React.ReactNode;
  if (!enabled) {
    visual = <div className="h-full w-full bg-secondary" />;
  } else if (!custom && effect === 'cycle') {
    visual = (
      <div className="flex h-full w-full items-center justify-center">
        <div
          className="preview-ring rainbow-ring h-[72px] w-[72px] rounded-full"
          style={capStyle}
        />
      </div>
    );
  } else if (!custom && effect === 'rainbow') {
    visual = <div className="preview-rainbow h-full w-full" style={capStyle} />;
  } else if (!custom && effect === 'wave') {
    visual = (
      <div className="preview-wave h-full w-full" style={capStyle}>
        <div className="preview-wave-stripes h-full w-full" style={capStyle} />
      </div>
    );
  } else if (!custom && effect === 'comet') {
    visual = (
      <div
        className="preview-comet h-full w-full"
        style={
          {
            '--led-color': colour,
            ...capStyle,
          } as CSSProperties
        }
      />
    );
  } else if (!custom && effect === 'static') {
    visual = <div className="h-full w-full" style={{ background: colour }} />;
  } else if (!custom && effect === 'breathing') {
    visual = (
      <div
        className="preview-breathing h-full w-full"
        style={{ background: colour, ...capStyle }}
      />
    );
  } else if (!custom && effect === 'multi-colour') {
    visual = (
      <div className="preview-blocks flex h-full w-[200%]" style={capStyle}>
        {[...stops, ...stops].map((stop, i) => (
          <div key={i} className="h-full flex-1" style={{ background: stop }} />
        ))}
      </div>
    );
  } else {
    // Custom gradient / Custom Rainbow: the stops themselves flow.
    visual = (
      <div
        className="preview-gradient-flow h-full w-full"
        style={{
          background: `linear-gradient(to right, ${stops.join(', ')}, ${stops[0]})`,
          backgroundSize: '200% 100%',
          ...capStyle,
        }}
      />
    );
  }

  // Caption sits below the preview box (never inside it) with clear
  // breathing room, and says only what the preview shows. No extra
  // box underneath it: a quiet label, then the effect name picked
  // out in a soft violet-to-rose gradient.
  const captionLabel = label === 'Rainbow Wave' ? 'Rainbow Waves' : label;
  return (
    <div className="flex flex-col gap-3">
      <figure
        className="relative h-24 overflow-hidden rounded-xl border border-border"
        data-paused={paused}
        aria-label={`Preview of ${captionLabel}`}
      >
        <div
          aria-hidden
          className="preview-stage h-full w-full"
          data-paused={paused}
          style={
            {
              '--led-duration': `${durationSeconds.toFixed(2)}s`,
              filter: stageFilter,
            } as CSSProperties
          }
        >
          {visual}
        </div>
      </figure>
      <p className="flex items-baseline gap-1.5 whitespace-nowrap px-1 leading-none">
        <span className="text-[11px] font-medium uppercase tracking-[0.14em] text-muted-foreground">
          Preview of
        </span>
        <span className="bg-gradient-to-r from-violet-300 via-fuchsia-300 to-rose-300 bg-clip-text text-[13px] font-semibold tracking-tight text-transparent">
          {captionLabel}
        </span>
      </p>
    </div>
  );
}

export const SidebarPreview = memo(SidebarPreviewInner);
