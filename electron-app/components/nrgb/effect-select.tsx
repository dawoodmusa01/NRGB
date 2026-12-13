'use client';

import { memo, useEffect, useRef, useState, type KeyboardEvent } from 'react';
import { Check, ChevronDown } from 'lucide-react';
import { cn } from '@/lib/utils';
import { EFFECTS, type EffectId } from '@/lib/nrgb-data';

type EffectSelectProps = {
  value: EffectId;
  onChange: (value: EffectId) => void;
  labelId: string;
  /** Design effects the backend actually offers; the rest stay disabled. */
  available: EffectId[];
};

function EffectSelectInner({ value, onChange, labelId, available }: EffectSelectProps) {
  const [open, setOpen] = useState(false);
  const rootRef = useRef<HTMLDivElement>(null);
  const buttonRef = useRef<HTMLButtonElement>(null);
  const current = EFFECTS.find((e) => e.id === value);

  useEffect(() => {
    if (!open) return;
    const handlePointer = (event: PointerEvent) => {
      if (!rootRef.current?.contains(event.target as Node)) setOpen(false);
    };
    document.addEventListener('pointerdown', handlePointer);
    return () => document.removeEventListener('pointerdown', handlePointer);
  }, [open]);

  const select = (id: EffectId) => {
    if (!available.includes(id)) return;
    onChange(id);
    setOpen(false);
    buttonRef.current?.focus();
  };

  const handleKeyDown = (event: KeyboardEvent<HTMLDivElement>) => {
    if (event.key === 'Escape' && open) {
      event.preventDefault();
      setOpen(false);
      buttonRef.current?.focus();
    }
  };

  return (
    <div ref={rootRef} className="relative" onKeyDown={handleKeyDown}>
      <button
        ref={buttonRef}
        type="button"
        id={`${labelId}-button`}
        aria-haspopup="listbox"
        aria-expanded={open}
        aria-labelledby={`${labelId} ${labelId}-button`}
        onClick={() => setOpen((o) => !o)}
        className="flex h-11 w-full items-center gap-3 rounded-lg border border-border bg-background px-3 text-sm transition-colors duration-200 ease-out hover:border-primary/60 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
      >
        <span
          aria-hidden
          className={
            value === 'cycle' || value === 'rainbow'
              ? 'rainbow-ring h-5 w-5 shrink-0 rounded-full'
              : 'h-5 w-5 shrink-0 rounded-full'
          }
          style={
            value === 'static' || value === 'breathing' || value === 'comet'
              ? { background: '#a020f0' }
              : value === 'wave'
                ? {
                    background:
                      'linear-gradient(135deg,#ff0000,#ffd400,#00e65c,#0057ff,#a020f0)',
                  }
                : value === 'custom-rainbow' || value === 'multi-colour' || value === 'gradient'
                  ? { background: 'linear-gradient(to right,#a020f0,#ff4fa3,#00e5ff)' }
                  : undefined
          }
        />
        <span className="flex-1 text-left">{current?.label}</span>
        <ChevronDown
          aria-hidden
          className={cn(
            'h-4 w-4 text-muted-foreground transition-transform duration-200 ease-out',
            open && 'rotate-180',
          )}
        />
      </button>

      <ul
        role="listbox"
        aria-labelledby={labelId}
        aria-hidden={!open}
        className={cn(
          'absolute inset-x-0 top-full z-20 mt-2 flex flex-col gap-0.5 rounded-lg border border-border bg-popover p-1 shadow-2xl transition-all duration-200 ease-out',
          open
            ? 'translate-y-0 opacity-100'
            : 'pointer-events-none -translate-y-1 opacity-0 invisible',
        )}
      >
        {EFFECTS.map((effect) => {
          const selected = effect.id === value;
          const disabled = !available.includes(effect.id);
          return (
            <li
              key={effect.id}
              role="option"
              aria-selected={selected}
              aria-disabled={disabled}
              title={disabled ? 'Not offered by the Neuro Engine' : undefined}
              tabIndex={open && !disabled ? 0 : -1}
              onClick={() => select(effect.id)}
              onKeyDown={(event) => {
                if (event.key === 'Enter' || event.key === ' ') {
                  event.preventDefault();
                  select(effect.id);
                }
              }}
              className={cn(
                'flex h-10 items-center justify-between rounded-md px-3 text-sm outline-none transition-colors duration-150',
                disabled
                  ? 'cursor-not-allowed text-muted-foreground opacity-40'
                  : 'cursor-pointer hover:bg-accent focus-visible:bg-accent',
                selected && !disabled ? 'text-foreground' : 'text-muted-foreground',
              )}
            >
              {effect.label}
              {selected && <Check aria-hidden className="h-4 w-4 text-primary" />}
            </li>
          );
        })}
      </ul>
    </div>
  );
}

export const EffectSelect = memo(EffectSelectInner);
