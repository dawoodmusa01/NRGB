import { memo } from 'react';
import { Power } from 'lucide-react';
import { cn } from '@/lib/utils';

type PageHeaderProps = {
  title: string;
  subtitle: string;
  lightingEnabled: boolean;
  onToggleLighting: () => void;
  /** True while a power off/re-apply is waiting on the backend. */
  toggleDisabled?: boolean;
};

function PageHeaderInner({
  title,
  subtitle,
  lightingEnabled,
  onToggleLighting,
  toggleDisabled = false,
}: PageHeaderProps) {
  return (
    <header className="flex flex-col gap-4 sm:flex-row sm:items-start sm:justify-between">
      <div className="flex gap-4">
        <span
          aria-hidden
          className="w-1 shrink-0 self-stretch rounded-full bg-primary shadow-glow"
        />
        <div className="flex flex-col gap-1">
          <h1 className="text-3xl font-bold tracking-tight text-balance md:text-4xl">{title}</h1>
          <p className="text-base leading-relaxed text-muted-foreground text-pretty">{subtitle}</p>
        </div>
      </div>

      <button
        type="button"
        role="switch"
        aria-checked={lightingEnabled}
        onClick={onToggleLighting}
        disabled={toggleDisabled}
        className="flex h-11 shrink-0 items-center gap-3 self-start rounded-full border border-border bg-card pr-2 pl-4 text-sm transition-all duration-200 ease-out hover:border-primary/60 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring disabled:cursor-not-allowed disabled:opacity-50 disabled:hover:border-border"
      >
        <span
          aria-hidden
          className={cn(
            'h-2 w-2 rounded-full transition-colors duration-200',
            lightingEnabled
              ? 'bg-success shadow-[0_0_8px_var(--success)]'
              : 'bg-muted-foreground',
          )}
        />
        <span>{lightingEnabled ? 'Lighting enabled' : 'Lighting disabled'}</span>
        <span
          aria-hidden
          className={cn(
            'flex h-8 w-8 items-center justify-center rounded-full transition-all duration-200 ease-out',
            lightingEnabled ? 'bg-primary/20 text-primary' : 'bg-secondary text-muted-foreground',
          )}
        >
          <Power className="h-4 w-4" />
        </span>
      </button>
    </header>
  );
}

export const PageHeader = memo(PageHeaderInner);
