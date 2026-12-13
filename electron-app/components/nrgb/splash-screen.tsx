'use client';

import { useEffect, useRef } from 'react';
import { cn } from '@/lib/utils';

// Modern premium splash: ONE thin rainbow wave line, nothing else.
// No box, no panel, no multiple layers — a single luminous line
// flowing like a wave across a deep dark background, the N/RGB
// logo above and the genuine loading status below. The line is
// tapered: it fades into the dark at both ends and carries a
// bright core in the middle, with the rainbow travelling along
// it and the whole curve breathing slowly. No fake percentages;
// the splash leaves only when the app is ready, and a real
// startup failure shows a clear error with Retry.

export type SplashState =
  | { kind: 'loading'; status: string }
  | { kind: 'error'; message: string; onRetry: () => void };

// __WAVE_DRAW_START__
// Pure single-line wave renderer, shared by the splash and design
// previews. One thin line only: a soft halo pass and a tapered
// bright core pass of the SAME line, rainbow colours travelling
// along it, curve morphing slowly, time-based phase so the
// animation never restarts or jumps.
const SPECTRUM: ReadonlyArray<readonly [number, number, number]> = [
  [255, 59, 48], // red
  [255, 138, 61], // orange
  [255, 212, 59], // yellow
  [61, 220, 132], // green
  [45, 212, 191], // turquoise
  [34, 211, 238], // cyan
  [47, 123, 255], // electric blue
  [139, 92, 246], // purple
  [217, 70, 239], // magenta
  [255, 46, 136], // hot pink
];

function spectrumColour(t: number): readonly [number, number, number] {
  const wrapped = ((t % 1) + 1) % 1;
  const pos = wrapped * SPECTRUM.length;
  const i = Math.floor(pos) % SPECTRUM.length;
  const j = (i + 1) % SPECTRUM.length;
  const f = pos - Math.floor(pos);
  // Smoothstep easing so hues melt into each other, never band.
  const s = f * f * (3 - 2 * f);
  const a = SPECTRUM[i];
  const b = SPECTRUM[j];
  return [
    a[0] + (b[0] - a[0]) * s,
    a[1] + (b[1] - a[1]) * s,
    a[2] + (b[2] - a[2]) * s,
  ];
}

function rgba(c: readonly [number, number, number], alpha: number): string {
  return `rgba(${c[0] | 0},${c[1] | 0},${c[2] | 0},${alpha.toFixed(3)})`;
}

export function drawWaveLine(
  ctx: CanvasRenderingContext2D,
  width: number,
  height: number,
  timeSec: number,
): void {
  ctx.clearRect(0, 0, width, height);
  const midY = height / 2;
  // The whole wave breathes: amplitude swells and settles slowly.
  const breathe = 0.82 + 0.18 * Math.sin(timeSec * 0.55);
  const amp = height * 0.38 * breathe;

  const steps = 180;
  const points: Array<{ x: number; y: number; taper: number }> = [];
  for (let i = 0; i <= steps; i += 1) {
    const u = i / steps;
    // Amplitude tapers at the edges so the line enters and exits
    // the dark cleanly; three sine components keep it organic
    // without ever looking mechanical.
    const taper = Math.sin(u * Math.PI) ** 0.45;
    const y =
      midY +
      Math.sin(u * Math.PI * 2.1 - timeSec * 1.45) * amp * taper +
      Math.sin(u * Math.PI * 4.3 - timeSec * 2.2) * amp * 0.20 * taper +
      Math.sin(u * Math.PI * 7.0 - timeSec * 3.1) * amp * 0.055 * taper;
    points.push({ x: u * width, y, taper });
  }

  // Colours travel along the line: the spectrum offset drifts
  // with time, so hues flow left-to-right and wrap seamlessly.
  const travel = timeSec * 0.045;
  const colourAt = (u: number) => spectrumColour(u * 0.85 - travel);

  ctx.lineCap = 'round';
  ctx.lineJoin = 'round';

  // Pass 1 — halo: the same line, wider and faint, so the glow
  // follows the rainbow instead of being one flat purple blur.
  ctx.beginPath();
  points.forEach((p, i) => (i === 0 ? ctx.moveTo(p.x, p.y) : ctx.lineTo(p.x, p.y)));
  const halo = ctx.createLinearGradient(0, 0, width, 0);
  for (let s = 0; s <= 20; s += 1) {
    const u = s / 20;
    const edgeFade = Math.sin(u * Math.PI) ** 1.4;
    halo.addColorStop(u, rgba(colourAt(u), 0.16 * edgeFade));
  }
  ctx.strokeStyle = halo;
  ctx.lineWidth = Math.max(4, height * 0.07);
  ctx.shadowColor = 'rgba(139,92,246,0.35)';
  ctx.shadowBlur = height * 0.22;
  ctx.stroke();
  ctx.shadowBlur = 0;

  // Pass 2 — core: drawn segment by segment so thickness and
  // brightness taper into the dark at both ends and peak in the
  // middle, with a whisper of white mixed into the brightest
  // part for that luminous, expensive feel.
  const coreWidth = Math.max(2, height * 0.034);
  for (let i = 0; i < steps; i += 1) {
    const a = points[i];
    const b = points[i + 1];
    const u = (i + 0.5) / steps;
    const taper = (a.taper + b.taper) / 2;
    const c = colourAt(u);
    const lift = taper * taper * 0.35;
    const bright: readonly [number, number, number] = [
      c[0] + (255 - c[0]) * lift,
      c[1] + (255 - c[1]) * lift,
      c[2] + (255 - c[2]) * lift,
    ];
    ctx.beginPath();
    ctx.moveTo(a.x, a.y);
    // Overlap into the next segment so the core is one smooth
    // stroke, never a row of beads.
    ctx.lineTo(b.x + (b.x - a.x) * 0.6, b.y + (b.y - a.y) * 0.6);
    // Born from the dark, dissolving back into it: alpha and
    // thickness both reach true zero at the ends, so the line
    // never looks cut off — it emerges and melts away.
    ctx.strokeStyle = rgba(bright, taper ** 1.6);
    ctx.lineWidth = Math.max(0.05, coreWidth * taper ** 0.8);
    ctx.stroke();
  }
}
// __WAVE_DRAW_END__

function WaveCanvas({ frozen }: { frozen: boolean }) {
  const canvasRef = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    const reduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
    let raf = 0;
    let running = true;
    const start = performance.now();

    const resize = () => {
      const rect = canvas.getBoundingClientRect();
      const dpr = Math.min(2, window.devicePixelRatio || 1);
      canvas.width = Math.max(1, Math.round(rect.width * dpr));
      canvas.height = Math.max(1, Math.round(rect.height * dpr));
      if (reduced || frozen) {
        drawWaveLine(ctx, canvas.width, canvas.height, 2.4);
      }
    };
    resize();
    const observer = new ResizeObserver(resize);
    observer.observe(canvas);

    const frame = (now: number) => {
      if (!running) return;
      if (!document.hidden) {
        drawWaveLine(ctx, canvas.width, canvas.height, (now - start) / 1000);
      }
      raf = requestAnimationFrame(frame);
    };
    if (!reduced && !frozen) raf = requestAnimationFrame(frame);

    return () => {
      running = false;
      cancelAnimationFrame(raf);
      observer.disconnect();
    };
  }, [frozen]);

  return <canvas ref={canvasRef} aria-hidden className="h-full w-full" />;
}

export function SplashScreen({
  state,
  leaving,
}: {
  state: SplashState;
  leaving: boolean;
}) {
  const isError = state.kind === 'error';

  // No scrollbar on the loading screen, ever: lock page scroll
  // while the splash is up and restore it when it leaves. The
  // native window buttons also take the splash colours so the
  // close/minimise/maximise corner melts into the design instead
  // of sitting on a mismatched rectangle.
  useEffect(() => {
    const html = document.documentElement;
    const body = document.body;
    const prevHtml = html.style.overflow;
    const prevBody = body.style.overflow;
    html.style.overflow = 'hidden';
    body.style.overflow = 'hidden';
    return () => {
      html.style.overflow = prevHtml;
      body.style.overflow = prevBody;
    };
  }, []);

  return (
    <div
      role={isError ? 'alertdialog' : 'status'}
      aria-label={isError ? 'N/RGB failed to start' : 'N/RGB is loading'}
      className={cn(
        'fixed inset-0 z-50 flex h-dvh flex-col items-center justify-center overflow-hidden bg-[#05070f] px-6 transition-opacity duration-500 ease-out',
        leaving && 'pointer-events-none opacity-0',
      )}
      style={{
        // Depth, not flatness: a deep violet aurora behind the
        // logo and wave, falling away to near-black at the edges
        // with a soft vignette.
        background: [
          'radial-gradient(ellipse 55% 38% at 50% 40%, rgba(109,64,246,0.20) 0%, rgba(109,64,246,0) 70%)',
          'radial-gradient(ellipse 80% 60% at 50% 44%, #151c42 0%, #0a0f1f 52%, #05070f 100%)',
        ].join(', '),
      }}
    >
      <style>{`
        @keyframes nrgb-splash-rise {
          from { opacity: 0; transform: translateY(14px); }
          to { opacity: 1; transform: none; }
        }
        @keyframes nrgb-splash-status {
          from { opacity: 0; transform: translateY(6px); }
          to { opacity: 1; transform: none; }
        }
        .nrgb-splash-rise { animation: nrgb-splash-rise 0.9s cubic-bezier(0.2,0.7,0.2,1) both; }
        .nrgb-splash-status { animation: nrgb-splash-status 0.45s cubic-bezier(0.2,0.7,0.2,1) both; }
        @media (prefers-reduced-motion: reduce) {
          .nrgb-splash-rise, .nrgb-splash-status { animation: none; }
        }
      `}</style>

      <div className="nrgb-splash-rise flex flex-col items-center gap-3">
        <span
          aria-hidden
          className="text-7xl font-black italic tracking-tight sm:text-8xl"
          style={{ filter: 'drop-shadow(0 0 26px rgba(139,92,246,0.45))' }}
        >
          <span className="bg-gradient-to-br from-[#c4b5fd] via-primary to-primary-strong bg-clip-text text-transparent">
            N
          </span>
          <span className="text-muted-foreground/70">/</span>
          <span className="text-foreground">RGB</span>
        </span>
        <span className="flex items-center gap-3 text-[11px] tracking-[0.34em] text-muted-foreground uppercase">
          <span aria-hidden className="h-px w-8 bg-gradient-to-r from-transparent to-primary/60" />
          Unified lighting control
          <span aria-hidden className="h-px w-8 bg-gradient-to-l from-transparent to-primary/60" />
        </span>
      </div>

      {/* Just the wave. No box, no border, no panel. */}
      <div
        className="nrgb-splash-rise mt-8 h-28 w-full max-w-2xl sm:h-36"
        style={{ animationDelay: '0.15s' }}
      >
        <WaveCanvas frozen={isError} />
      </div>

      {isError ? (
        <div className="mt-10 flex max-w-md flex-col items-center gap-3 text-center">
          <p className="text-sm font-medium text-foreground">
            N/RGB could not start
          </p>
          <p className="text-[13px] leading-relaxed text-muted-foreground">
            {state.message}
          </p>
          <button
            type="button"
            onClick={state.onRetry}
            className="mt-1 flex h-10 items-center rounded-lg bg-gradient-to-r from-primary to-primary-strong px-5 text-sm font-medium text-primary-foreground transition-all duration-200 ease-out hover:shadow-glow hover:brightness-110 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
          >
            Retry
          </button>
        </div>
      ) : (
        <div
          className="nrgb-splash-rise mt-10 flex flex-col items-center gap-2.5"
          style={{ animationDelay: '0.3s' }}
          aria-live="polite"
        >
          {/* Bold LOADING only — no dots after it. Below it, the
              genuine step that is loading right now, fading in
              each time the real startup step changes. */}
          <span className="pl-[0.55em] text-base font-extrabold tracking-[0.55em] text-foreground uppercase sm:text-lg">
            Loading
          </span>
          <span
            key={state.status}
            className="nrgb-splash-status text-[13px] text-muted-foreground"
          >
            {state.status}
          </span>
        </div>
      )}
    </div>
  );
}
