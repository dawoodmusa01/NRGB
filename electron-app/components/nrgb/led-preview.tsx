import type { CSSProperties } from 'react';
import { Activity } from 'lucide-react';
import { cn } from '@/lib/utils';
import { EFFECTS, type LightingState } from '@/lib/nrgb-data';
import { Card } from './primitives';

const LED_COUNT = 36;

function LedRow({
  ledClass,
  reflected,
  ledStyle,
}: {
  ledClass: string;
  reflected?: boolean;
  ledStyle?: CSSProperties;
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
      {Array.from({ length: LED_COUNT }, (_, i) => (
        <span
          key={i}
          className={cn('led aspect-square w-full rounded-sm', ledClass)}
          style={{ '--i': i, ...ledStyle } as CSSProperties}
        />
      ))}
    </div>
  );
}

export function LedPreview({
  lighting,
  lowCpu = false,
}: {
  lighting: LightingState;
  /** Cap the preview animation to ~30 updates/sec (Low CPU mode). */
  lowCpu?: boolean;
}) {
  const { enabled, effect, color, brightness, speed } = lighting;
  const effectLabel = EFFECTS.find((e) => e.id === effect)?.label ?? '';
  const durationSeconds = 10 - (speed / 100) * 8.8;
  // steps() quantizes the CSS animation so it repaints about 30 times
  // a second instead of every frame — same look, less CPU.
  const capStyle: CSSProperties = lowCpu
    ? { animationTimingFunction: `steps(${Math.max(1, Math.round(durationSeconds * 30))})` }
    : {};
  const stageStyle = {
    '--led-duration': `${durationSeconds.toFixed(2)}s`,
    '--led-brightness': (0.3 + (brightness / 100) * 0.7).toFixed(2),
    '--led-color': color,
    ...capStyle,
  } as CSSProperties;
  const ledClass = enabled ? `led-${effect}` : 'led-off';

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
              enabled ? 'animate-pulse text-primary' : 'text-muted-foreground',
            )}
            aria-hidden
          />
          Live lighting preview
        </h2>
        <p className="font-mono text-xs text-muted-foreground">
          {enabled ? effectLabel : 'Paused'}
          <span className="sr-only">
            {enabled
              ? `, brightness ${brightness}%, speed ${speed}%`
              : ', lighting is disabled'}
          </span>
        </p>
      </div>

      <div className="led-stage flex flex-col gap-2 py-2" data-enabled={enabled} style={stageStyle}>
        <LedRow ledClass={ledClass} ledStyle={capStyle} />
        <LedRow ledClass={ledClass} reflected ledStyle={capStyle} />
      </div>
    </Card>
  );
}
