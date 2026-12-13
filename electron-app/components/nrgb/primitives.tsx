import type { ComponentProps } from 'react';
import { cn } from '@/lib/utils';
import type { DeviceStatus } from '@/lib/nrgb-data';

export function Card({ className, ...props }: ComponentProps<'section'>) {
  return (
    <section
      className={cn('rounded-xl border border-border bg-card p-5 shadow-card md:p-6', className)}
      {...props}
    />
  );
}

type SwitchProps = {
  checked: boolean;
  onCheckedChange: (checked: boolean) => void;
  label: string;
  disabled?: boolean;
};

export function Switch({ checked, onCheckedChange, label, disabled }: SwitchProps) {
  return (
    <button
      type="button"
      role="switch"
      aria-checked={checked}
      aria-label={label}
      disabled={disabled}
      onClick={(event) => {
        event.stopPropagation();
        onCheckedChange(!checked);
      }}
      className={cn(
        'relative inline-flex h-6 w-11 shrink-0 items-center rounded-full border transition-colors duration-200 ease-out focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring focus-visible:ring-offset-2 focus-visible:ring-offset-card disabled:cursor-not-allowed disabled:opacity-40',
        checked ? 'border-primary bg-primary' : 'border-border bg-secondary',
      )}
    >
      <span
        aria-hidden
        className={cn(
          'size-4 rounded-full bg-foreground shadow-md transition-transform duration-200 ease-out',
          checked ? 'translate-x-6' : 'translate-x-1',
        )}
      />
    </button>
  );
}

export function StatusDot({ status }: { status: DeviceStatus }) {
  return (
    <span aria-hidden className="relative flex size-[9px] shrink-0">
      {status === 'active' && (
        <span className="animate-soft-pulse absolute inset-0 rounded-full bg-success" />
      )}
      <span
        className={cn(
          'relative size-[9px] rounded-full',
          status === 'active' && 'bg-success',
          status === 'off' && 'bg-muted-foreground',
          status === 'unsupported' && 'bg-border',
        )}
      />
    </span>
  );
}

export function Logo({ className }: { className?: string }) {
  return (
    <span className={cn('font-black italic tracking-tight', className)}>
      <span className="text-primary">N</span>
      <span className="text-muted-foreground">/</span>
      <span className="text-foreground">RGB</span>
    </span>
  );
}
