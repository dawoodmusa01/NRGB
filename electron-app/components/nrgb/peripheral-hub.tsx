import { useId, useState } from 'react';
import {
  ChevronDown,
  Headphones,
  Keyboard,
  Mouse,
  Palette,
  RefreshCw,
  type LucideIcon,
} from 'lucide-react';
import { cn } from '@/lib/utils';
import type { PeripheralCategory, PeripheralView } from '@/lib/nrgb-data';
import { StatusDot, Switch } from './primitives';

/**
 * Keyboard · Mouse · Headphones in one place. Collapsed, the card
 * says plainly whether anything is actually present ("Active" only
 * when the Neuro Engine reported a device — never invented) and
 * which of the three it found. Clicking expands the list inside
 * this same card: every present peripheral with its real status,
 * the one grouped sync switch, and a straight jump into the
 * Lighting Studio. There is no per-device toggle because the
 * backend exposes a single grouped 'peripherals' channel — the
 * switch and the row labels say exactly that.
 */

type PeripheralHubProps = {
  peripherals: PeripheralView[];
  /** Grouped 'peripherals' channel really controllable right now. */
  controllable: boolean;
  /** Grouped channel selected for the next apply. */
  syncSelected: boolean;
  /** Grouped channel confirmed lit by the last successful apply. */
  syncApplied: boolean;
  onToggleSync: () => void;
  /** Select the peripheral channel and open the Lighting Studio. */
  onOpenStudio: () => void;
  /** Apply current colour via official SDK (Razer Chroma). */
  onApplyPeripheral: (peripheral: PeripheralView) => void;
  animationDelay?: number;
};

const TRIO: { category: PeripheralCategory; label: string; icon: LucideIcon }[] = [
  { category: 'keyboard', label: 'Keyboard', icon: Keyboard },
  { category: 'mouse', label: 'Mouse', icon: Mouse },
  { category: 'headset', label: 'Headphones', icon: Headphones },
];

function SyncChip({
  syncApplied,
  syncSelected,
}: {
  syncApplied: boolean;
  syncSelected: boolean;
}) {
  return (
    <span
      className={cn(
        'shrink-0 rounded-full border px-3 py-1 text-xs font-medium',
        syncApplied
          ? 'border-success/40 bg-success/10 text-success'
          : syncSelected
            ? 'border-primary/50 bg-primary/10 text-primary'
            : 'border-border bg-secondary text-muted-foreground',
      )}
    >
      {syncApplied ? 'Synced' : syncSelected ? 'Selected' : 'Not synced'}
    </span>
  );
}

export function PeripheralHub({
  peripherals,
  controllable,
  syncSelected,
  syncApplied,
  onToggleSync,
  onOpenStudio,
  onApplyPeripheral,
  animationDelay = 0,
}: PeripheralHubProps) {
  const [open, setOpen] = useState(false);
  const panelId = useId();

  const present = peripherals.length > 0;
  const presentCategories = new Set(peripherals.map((p) => p.category));
  const detail = present
    ? `${peripherals.length} device${peripherals.length === 1 ? '' : 's'} detected — ${peripherals
        .map((p) => p.name)
        .join(', ')}`
    : 'No keyboard, mouse or headphones reported by the Neuro Engine yet';
  const syncNote = !present
    ? 'Nothing to sync yet — this switches on once a device is detected and its lighting control is verified.'
    : controllable
      ? 'Keyboard, mouse and headphones share one grouped channel, so they always sync together — this one switch covers all of them.'
      : peripherals.some((p) => p.sdkApply)
        ? 'Master sync is not verified for these devices yet, but Razer devices can take the current colour directly through the official Chroma SDK (Synapse must be running).'
        : 'Sync is unavailable: the Neuro Engine can see these devices, but their lighting control is not verified yet.';

  return (
    <article
      style={{ animationDelay: `${animationDelay}ms` }}
      className={cn(
        'animate-fade-up group relative overflow-hidden rounded-xl border border-border bg-card shadow-card transition-all duration-300 ease-out',
        open ? 'border-primary/60 shadow-glow' : 'hover:border-primary/60',
        !present && 'opacity-90',
      )}
    >
      <span
        aria-hidden
        className={cn(
          'absolute inset-y-0 left-0 w-[3px] transition-colors duration-300',
          present ? 'bg-primary' : 'bg-border',
        )}
      />
      <button
        type="button"
        aria-expanded={open}
        aria-controls={panelId}
        onClick={() => setOpen((value) => !value)}
        className="flex w-full items-center gap-4 p-4 pl-5 text-left focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-inset focus-visible:ring-ring"
      >
        {/* The trio in one cluster; a lit tile means that kind of
            device is really present, a dim tile means it is not. */}
        <span aria-hidden className="flex shrink-0 gap-2">
          {TRIO.map(({ category, label, icon: Icon }) => {
            const found = presentCategories.has(category);
            return (
              <span
                key={category}
                title={`${label}: ${found ? 'detected' : 'not detected'}`}
                className={cn(
                  'flex h-11 w-11 items-center justify-center rounded-xl border bg-card transition-colors duration-300',
                  found
                    ? 'border-primary/60 bg-primary/10 text-primary'
                    : 'border-border bg-secondary text-muted-foreground opacity-60',
                )}
              >
                <Icon strokeWidth={1.5} className="h-6 w-6" />
              </span>
            );
          })}
        </span>
        <span className="flex min-w-0 flex-1 flex-col gap-0.5">
          <span className="text-[17px] font-bold leading-tight">
            Keyboard · Mouse · Headphones
          </span>
          <span className="flex min-w-0 items-center gap-2 text-[13px]">
            <StatusDot status={present ? 'active' : 'unsupported'} />
            <span
              className={cn(
                'shrink-0 font-medium',
                present ? 'text-success' : 'text-muted-foreground',
              )}
            >
              {present ? 'Active' : 'Not detected'}
            </span>
            <span className="truncate text-muted-foreground" title={detail}>
              {detail}
            </span>
          </span>
        </span>
        {present && controllable && (
          <span className="hidden sm:block">
            <SyncChip syncApplied={syncApplied} syncSelected={syncSelected} />
          </span>
        )}
        <span
          aria-hidden
          className={cn(
            'flex h-9 w-9 shrink-0 items-center justify-center rounded-full border border-border bg-secondary text-muted-foreground transition-all duration-300 ease-out motion-reduce:transition-none',
            open && 'rotate-180 border-primary/60 text-primary',
          )}
        >
          <ChevronDown className="h-4 w-4" />
        </span>
      </button>

      {/* Expand in place: grid-rows 0fr -> 1fr animates the real
          height; visibility keeps collapsed controls out of the
          tab order and the accessibility tree. */}
      <div
        id={panelId}
        className={cn(
          'grid transition-all duration-300 ease-out motion-reduce:transition-none',
          open ? 'visible grid-rows-[1fr]' : 'invisible grid-rows-[0fr]',
        )}
      >
        <div className="min-h-0 overflow-hidden">
          <div className="flex flex-col gap-4 border-t border-border px-4 py-4 pl-5">
            <div className="flex flex-wrap items-center gap-4 rounded-lg border border-border bg-secondary/40 px-4 py-3">
              <span
                aria-hidden
                className={cn(
                  'flex h-10 w-10 shrink-0 items-center justify-center rounded-xl border',
                  controllable
                    ? 'border-primary/60 bg-primary/10 text-primary'
                    : 'border-border bg-secondary text-muted-foreground',
                )}
              >
                <RefreshCw strokeWidth={1.5} className="h-5 w-5" />
              </span>
              <div className="min-w-[200px] flex-1">
                <p className="font-medium">Sync with master effect</p>
                <p className="text-[13px] leading-relaxed text-muted-foreground">
                  {syncNote}
                </p>
              </div>
              <Switch
                checked={controllable && syncSelected}
                disabled={!controllable}
                onCheckedChange={onToggleSync}
                label="Sync keyboard, mouse and headphones with the master effect"
              />
            </div>

            {present ? (
              <ul className="flex flex-col divide-y divide-border">
                {peripherals.map((peripheral) => {
                  const Icon = peripheral.icon;
                  return (
                    <li
                      key={peripheral.id}
                      className="flex flex-wrap items-center gap-x-4 gap-y-2 py-3.5 first:pt-0 last:pb-0"
                    >
                      <span
                        aria-hidden
                        className={cn(
                          'flex h-10 w-10 shrink-0 items-center justify-center rounded-xl border',
                          peripheral.controllable || peripheral.sdkApply
                            ? 'border-primary/60 bg-primary/10 text-primary'
                            : 'border-border bg-secondary text-muted-foreground',
                        )}
                      >
                        <Icon strokeWidth={1.5} className="h-6 w-6" />
                      </span>
                      <div className="min-w-[180px] flex-1">
                        <p className="font-medium leading-tight">{peripheral.name}</p>
                        <p className="text-[13px] leading-relaxed text-muted-foreground">
                          {peripheral.categoryLabel} · {peripheral.note}
                        </p>
                      </div>
                      <div className="flex shrink-0 items-center gap-2">
                        {controllable && (
                          <SyncChip
                            syncApplied={syncApplied}
                            syncSelected={syncSelected}
                          />
                        )}
                        <span
                          className={cn(
                            'rounded-full border px-3 py-1 text-xs font-medium',
                            peripheral.controllable
                              ? 'border-success/40 bg-success/10 text-success'
                              : 'border-border bg-secondary text-muted-foreground',
                          )}
                        >
                          {peripheral.statusLabel}
                        </span>
                      </div>
                      <button
                        type="button"
                        disabled={!peripheral.controllable && !peripheral.sdkApply}
                        onClick={() =>
                          peripheral.sdkApply
                            ? onApplyPeripheral(peripheral)
                            : onOpenStudio()
                        }
                        title={
                          peripheral.sdkApply
                            ? `Apply the current colour to ${peripheral.name} via Razer Chroma SDK`
                            : peripheral.controllable
                              ? `Pick a colour for ${peripheral.name} in the Lighting Studio`
                              : peripheral.note
                        }
                        className={cn(
                          'flex h-10 shrink-0 items-center gap-2 rounded-lg border px-4 text-sm font-medium transition-all duration-200 ease-out focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring',
                          peripheral.controllable || peripheral.sdkApply
                            ? 'border-primary/60 hover:border-primary hover:bg-accent'
                            : 'cursor-not-allowed border-border text-muted-foreground opacity-50',
                        )}
                      >
                        <Palette
                          aria-hidden
                          className={cn(
                            'h-4 w-4',
                            peripheral.controllable || peripheral.sdkApply
                              ? 'text-primary'
                              : 'text-muted-foreground',
                          )}
                        />
                        Apply colour
                      </button>
                    </li>
                  );
                })}
              </ul>
            ) : (
              <div className="flex flex-col gap-1 py-1">
                <p className="font-medium">
                  No keyboard, mouse or headphones detected yet
                </p>
                <p className="max-w-2xl text-[13px] leading-relaxed text-muted-foreground">
                  The Neuro Engine has not reported a keyboard, mouse or
                  headphone on this system, so there is nothing to sync or
                  colour yet. Razer and HP OMEN devices will appear here
                  automatically once the Neuro Engine detects them — their
                  lighting status is confirmed at detection, never claimed
                  in advance.
                </p>
              </div>
            )}
          </div>
        </div>
      </div>
    </article>
  );
}
