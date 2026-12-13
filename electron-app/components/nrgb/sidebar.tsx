import { memo } from 'react';
import { cn } from '@/lib/utils';
import { NAV_ITEMS, type LightingState, type NavId } from '@/lib/nrgb-data';
import { Logo } from './primitives';
import { SidebarPreview } from './led-preview';

type NavProps = {
  page: NavId;
  onNavigate: (page: NavId) => void;
  syncedCount: number;
  supportedCount: number;
  version: string;
  /** Draft lighting for the animated preview above Sync Status. */
  lighting: LightingState;
  selectedCount: number;
  /** Draft matches the applied snapshot on every selected channel. */
  previewSynced: boolean;
  lowCpu: boolean;
};

function SidebarInner({
  page,
  onNavigate,
  syncedCount,
  supportedCount,
  version,
  lighting,
  selectedCount,
  previewSynced,
  lowCpu,
}: NavProps) {
  return (
    <aside className="sticky top-10 hidden h-[calc(100vh-2.5rem)] w-[220px] shrink-0 flex-col gap-8 border-r border-border bg-sidebar p-5 lg:flex">
      <div className="flex flex-col gap-1 px-2 pt-2">
        <Logo className="text-4xl" />
        <p className="text-xs text-muted-foreground">Unified lighting control</p>
      </div>

      <nav aria-label="Main">
        <ul className="flex flex-col gap-1">
          {NAV_ITEMS.map(({ id, label, icon: Icon }) => {
            const active = id === page;
            return (
              <li key={id}>
                <button
                  type="button"
                  onClick={() => onNavigate(id)}
                  aria-current={active ? 'page' : undefined}
                  className={cn(
                    'flex h-11 w-full items-center gap-3 rounded-lg px-3 text-[15px] transition-all duration-200 ease-out focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring',
                    active
                      ? 'bg-gradient-to-r from-primary to-primary-strong font-medium text-primary-foreground shadow-glow'
                      : 'text-muted-foreground hover:bg-accent hover:text-foreground',
                  )}
                >
                  <Icon className="h-5 w-5 shrink-0" aria-hidden />
                  {label}
                </button>
              </li>
            );
          })}
        </ul>
      </nav>

      <div className="mt-auto flex flex-col gap-3">
        <SidebarPreview
          lighting={lighting}
          lowCpu={lowCpu}
          selectedCount={selectedCount}
          synced={previewSynced}
        />
        <div className="flex flex-col gap-1 rounded-xl border border-border bg-card p-3">
          <p className="text-xs text-muted-foreground">Sync status</p>
          <p className="text-sm font-medium">
            {syncedCount} of {supportedCount} synced
          </p>
          <p className="font-mono text-xs text-muted-foreground">v{version} · ASUS only</p>
        </div>
      </div>
    </aside>
  );
}

function MobileNavInner({ page, onNavigate }: Pick<NavProps, 'page' | 'onNavigate'>) {
  return (
    <div className="sticky top-10 z-30 flex flex-col gap-3 border-b border-border bg-sidebar/95 px-4 pt-4 pb-3 backdrop-blur lg:hidden">
      <Logo className="text-2xl" />
      <nav aria-label="Main" className="-mx-4 overflow-x-auto px-4">
        <ul className="flex w-max gap-2">
          {NAV_ITEMS.map(({ id, label, icon: Icon }) => {
            const active = id === page;
            return (
              <li key={id}>
                <button
                  type="button"
                  onClick={() => onNavigate(id)}
                  aria-current={active ? 'page' : undefined}
                  className={cn(
                    'flex h-9 items-center gap-2 whitespace-nowrap rounded-lg px-3 text-sm transition-all duration-200 ease-out',
                    active
                      ? 'bg-gradient-to-r from-primary to-primary-strong text-primary-foreground'
                      : 'bg-card text-muted-foreground',
                  )}
                >
                  <Icon className="h-4 w-4" aria-hidden />
                  {label}
                </button>
              </li>
            );
          })}
        </ul>
      </nav>
    </div>
  );
}

export const Sidebar = memo(SidebarInner);
export const MobileNav = memo(MobileNavInner);
