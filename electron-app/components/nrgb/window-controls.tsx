'use client';

import { useEffect, useState } from 'react';
import { Copy, Minus, Square, X } from 'lucide-react';
import { cn } from '@/lib/utils';

/**
 * Window controls as neat boxes, flush in the top-right corner:
 * minimise, maximise/restore, close — three equal rectangular
 * boxes in one row, no circles, no stray line underneath.
 * Fixed above everything (including the splash) so the window
 * can always be closed, even while loading.
 */
export function WindowControls() {
  const [maximized, setMaximized] = useState(false);

  useEffect(() => {
    const off = window.nrgb?.onWindowState?.((state) => {
      setMaximized(Boolean(state?.maximized));
    });
    return () => {
      if (typeof off === 'function') off();
    };
  }, []);

  const control = (action: 'minimize' | 'maximize' | 'close') => {
    void window.nrgb?.windowControl?.(action).then((res) => {
      const r = res as { maximized?: boolean } | undefined;
      if (typeof r?.maximized === 'boolean') setMaximized(r.maximized);
    });
  };

  const box =
    'titlebar-no-drag flex h-10 w-[46px] items-center justify-center border-l border-border/60 text-muted-foreground transition-colors duration-150 ease-out focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-inset focus-visible:ring-ring';

  return (
    <div
      className="fixed right-0 top-0 z-[60] flex items-stretch"
      role="group"
      aria-label="Window controls"
    >
      <button
        type="button"
        aria-label="Minimise"
        title="Minimise"
        onClick={() => control('minimize')}
        className={cn(box, 'hover:bg-accent hover:text-foreground')}
      >
        <Minus aria-hidden className="h-4 w-4" />
      </button>
      <button
        type="button"
        aria-label={maximized ? 'Restore' : 'Maximise'}
        title={maximized ? 'Restore' : 'Maximise'}
        onClick={() => control('maximize')}
        className={cn(box, 'hover:bg-accent hover:text-foreground')}
      >
        {maximized ? (
          <Copy aria-hidden className="h-3.5 w-3.5 -scale-x-100" />
        ) : (
          <Square aria-hidden className="h-3.5 w-3.5" />
        )}
      </button>
      <button
        type="button"
        aria-label="Close"
        title="Close"
        onClick={() => control('close')}
        className={cn(box, 'hover:bg-[#e81123] hover:text-white')}
      >
        <X aria-hidden className="h-4 w-4" />
      </button>
    </div>
  );
}
