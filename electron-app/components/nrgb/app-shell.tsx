'use client';

import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { RefreshCw, ShieldAlert } from 'lucide-react';
import {
  EFFECTS,
  INITIAL_LIGHTING,
  PAGE_COPY,
  availableEffectIds,
  backendEffectName,
  buildHardwareView,
  type LightingState,
  type NavId,
} from '@/lib/nrgb-data';
import {
  APP_VERSION,
  DEFAULT_SETTINGS,
  applyBackend,
  detectBackend,
  getSettingsBackend,
  profileApplyBackend,
  profileListBackend,
  profileLoadBackend,
  profileSaveBackend,
  restoreBackend,
  setSettingsBackend,
  type DetectResult,
  type NrgbSettings,
} from '@/lib/nrgb-backend';
import { MobileNav, Sidebar } from './sidebar';
import { PageHeader } from './page-header';
import { LedPreview } from './led-preview';
import { DeviceCards } from './device-cards';
import { LightingStudio } from './lighting-studio';
import { DeviceZones } from './device-zones';
import { AboutPanel, Compatibility, SettingsPanel, SyncCenter } from './secondary-pages';

type Notice = { title: string; detail: string | null; retry: boolean };

export function AppShell() {
  const [page, setPage] = useState<NavId>('home');
  const [lighting, setLighting] = useState<LightingState>(INITIAL_LIGHTING);
  const [detect, setDetect] = useState<DetectResult | null>(null);
  const [selected, setSelected] = useState<string[]>([]);
  const [applied, setApplied] = useState<string[]>([]);
  const [applying, setApplying] = useState(false);
  const [applyMessage, setApplyMessage] = useState<string | null>(null);
  const [notice, setNotice] = useState<Notice | null>(null);
  const [settings, setSettings] = useState<NrgbSettings>(DEFAULT_SETTINGS);
  const [settingsSaving, setSettingsSaving] = useState(false);
  const applyMessageTimer = useRef<number | null>(null);
  const restoreAttempted = useRef(false);

  const selectedSet = useMemo(() => new Set(selected), [selected]);
  const appliedSet = useMemo(() => new Set(applied), [applied]);
  const hardware = useMemo(
    () => buildHardwareView(detect, selectedSet, appliedSet, lighting.enabled),
    [detect, selectedSet, appliedSet, lighting.enabled],
  );
  const availableEffects = useMemo(
    () => availableEffectIds(detect?.effects ?? []),
    [detect],
  );
  const version = detect?.version ?? APP_VERSION;

  const showApplyMessage = useCallback((message: string) => {
    setApplyMessage(message);
    if (applyMessageTimer.current !== null) {
      window.clearTimeout(applyMessageTimer.current);
    }
    applyMessageTimer.current = window.setTimeout(() => setApplyMessage(null), 3500);
  }, []);

  const runDetect = useCallback(async (selectAllControllable: boolean) => {
    const result = await detectBackend();
    setDetect(result);
    const view = buildHardwareView(result, new Set(), new Set(), true);
    setSelected((current) =>
      selectAllControllable
        ? view.controllableChannels
        : current.filter((channel) => view.controllableChannels.includes(channel)),
    );
    setApplied((current) =>
      current.filter((channel) => view.controllableChannels.includes(channel)),
    );
    const effects = availableEffectIds(result.effects);
    setLighting((current) =>
      effects.length > 0 && !effects.includes(current.effect)
        ? { ...current, effect: effects[0] }
        : current,
    );
    return result;
  }, []);

  // Real hardware state on open — no dummy devices before this resolves.
  // Settings load alongside; with "Restore last effect" ON, the saved
  // "last" profile is applied exactly once and the applied state comes
  // from the backend's real answer.
  useEffect(() => {
    let cancelled = false;
    void (async () => {
      const [settingsResult, detectResult] = await Promise.all([
        getSettingsBackend(),
        runDetect(true),
      ]);
      if (cancelled) return;
      setSettings(settingsResult.settings);
      if (!settingsResult.ok) {
        // Outside the desktop app there is no settings store at all;
        // the controller banner already says so, and a toggle attempt
        // will report the failure. A real load error gets its banner.
        if (!settingsResult.backendUnavailable) {
          setNotice({
            title: 'Could not load settings',
            detail: settingsResult.error,
            retry: false,
          });
        }
        return;
      }
      if (!settingsResult.settings.restore || restoreAttempted.current) return;
      restoreAttempted.current = true;

      const list = await profileListBackend();
      if (cancelled) return;
      if (!list.ok) {
        setNotice({
          title: 'Could not restore the last effect',
          detail: list.error,
          retry: list.backendUnavailable === true,
        });
        return;
      }
      if (!list.profiles.includes('last')) return; // nothing saved yet

      // Best effort: reflect the saved lighting in the UI. The apply
      // below is what actually decides success.
      const loaded = await profileLoadBackend('last');
      if (cancelled) return;
      if (loaded.ok && loaded.profile) {
        const profile = loaded.profile;
        const effectId = EFFECTS.find(
          (effect) =>
            effect.id === profile.effect ||
            backendEffectName(effect.id, detectResult.effects) === profile.effect,
        )?.id;
        setLighting((current) => ({
          ...current,
          ...(effectId ? { effect: effectId } : {}),
          ...(profile.color && /^#[0-9a-fA-F]{6}$/.test(profile.color)
            ? { color: profile.color.toLowerCase() }
            : {}),
          ...(profile.brightness !== null
            ? { brightness: Math.min(100, Math.max(0, Math.round(profile.brightness))) }
            : {}),
          ...(profile.speed !== null
            ? { speed: Math.min(100, Math.max(0, Math.round(profile.speed))) }
            : {}),
        }));
      }

      const result = await profileApplyBackend('last');
      if (cancelled) return;
      if (result.ok) {
        setApplied(result.appliedChannels);
        if (result.appliedChannels.length > 0) {
          setSelected(result.appliedChannels);
        }
        if (result.skippedChannels.length > 0) {
          setSelected((current) =>
            current.filter((channel) => !result.skippedChannels.includes(channel)),
          );
        }
      } else {
        setNotice({
          title: 'Could not restore the last effect',
          detail: result.error,
          retry: result.backendUnavailable === true,
        });
      }
    })();
    return () => {
      cancelled = true;
    };
  }, [runDetect]);

  const toggleSetting = useCallback(
    async (id: keyof NrgbSettings, checked: boolean) => {
      const previous = settings;
      setSettings({ ...settings, [id]: checked });
      setSettingsSaving(true);
      const result = await setSettingsBackend({ [id]: checked });
      setSettingsSaving(false);
      if (result.ok) {
        setSettings(result.settings);
      } else {
        // The save really failed — put the toggle back and say why.
        setSettings(previous);
        setNotice({
          title: 'Could not save settings',
          detail: result.error,
          retry: false,
        });
      }
    },
    [settings],
  );

  const updateLighting = (patch: Partial<LightingState>) => {
    setLighting((l) => ({ ...l, ...patch }));
    // The hardware still shows the old settings, so "Synced" no longer
    // describes the current selection until the next successful apply.
    if (
      patch.effect !== undefined ||
      patch.color !== undefined ||
      patch.brightness !== undefined ||
      patch.speed !== undefined
    ) {
      setApplied([]);
    }
  };

  const restoreChannels = useCallback(async (channels: string[]) => {
    if (channels.length === 0) return true;
    const result = await restoreBackend(channels);
    if (result.ok) {
      setApplied((current) => current.filter((channel) => !channels.includes(channel)));
      return true;
    }
    setNotice({
      title: 'Could not restore the previous lighting',
      detail: result.error,
      retry: result.backendUnavailable === true,
    });
    return false;
  }, []);

  /** Deselecting a synced channel hands it back to its previous lighting. */
  const deselectChannels = useCallback(
    (channels: string[]) => {
      setSelected((current) => current.filter((channel) => !channels.includes(channel)));
      const synced = channels.filter((channel) => appliedSet.has(channel));
      if (synced.length > 0) void restoreChannels(synced);
    },
    [appliedSet, restoreChannels],
  );

  const toggleDevice = (id: string) => {
    const device = hardware.devices.find((d) => d.id === id);
    if (!device || !device.supported) return;
    if (device.enabled) {
      deselectChannels(device.channels);
    } else {
      setSelected((current) => Array.from(new Set([...current, ...device.channels])));
    }
  };

  const toggleZone = (channels: string[]) => {
    if (channels.length === 0) return;
    if (channels.every((channel) => selectedSet.has(channel))) {
      deselectChannels(channels);
    } else {
      setSelected((current) => Array.from(new Set([...current, ...channels])));
    }
  };

  const selectAll = () => setSelected(hardware.controllableChannels);

  const toggleLighting = () => {
    const nextEnabled = !lighting.enabled;
    setLighting((l) => ({ ...l, enabled: nextEnabled }));
    if (!nextEnabled && applied.length > 0) {
      void restoreChannels(applied);
    }
  };

  const apply = async () => {
    if (applying || selected.length === 0) return;
    const effectName = backendEffectName(lighting.effect, detect?.effects ?? []);
    if (effectName === null) {
      showApplyMessage('Effect not supported');
      setNotice({
        title: 'This effect is not offered by the backend',
        detail: 'Pick one of the available effects and apply again.',
        retry: false,
      });
      return;
    }
    setApplying(true);
    setNotice(null);
    const result = await applyBackend({
      channels: selected,
      effect: effectName,
      color: lighting.color,
      brightness: lighting.brightness,
      speed: lighting.speed,
    });
    setApplying(false);
    if (result.ok) {
      // Only channels the backend actually wrote count as synced;
      // skipped ones (no lights on that channel) never do, and a
      // partial apply is not a failure banner.
      const appliedChannels = result.appliedChannels;
      setApplied(appliedChannels);
      if (result.skippedChannels.length > 0) {
        setSelected((current) =>
          current.filter((channel) => !result.skippedChannels.includes(channel)),
        );
      }
      showApplyMessage(
        `Applied to ${appliedChannels.length} channel${appliedChannels.length === 1 ? '' : 's'}`,
      );
      // Remember this as the "last" profile for restore-on-open.
      // Silent in the UI; a failure is logged, never faked.
      if (appliedChannels.length > 0) {
        void profileSaveBackend({
          name: 'last',
          channels: appliedChannels,
          effect: effectName,
          color: lighting.color,
          brightness: lighting.brightness,
          speed: lighting.speed,
        }).then((saved) => {
          if (!saved.ok) console.error('Could not save last profile:', saved.error);
        });
      }
      if (result.safeMode || result.halted) {
        setNotice({
          title: result.halted ? 'Lighting control halted' : 'Safe mode is on',
          detail: result.error,
          retry: false,
        });
      }
      return;
    }
    if (result.appliedChannels.length > 0) {
      setApplied((current) => Array.from(new Set([...current, ...result.appliedChannels])));
    }
    showApplyMessage('Apply failed');
    setNotice({
      title: result.halted
        ? 'Lighting control halted'
        : result.safeMode
          ? 'Safe mode blocked the apply'
          : 'Could not apply lighting',
      detail: result.error,
      retry: result.backendUnavailable === true,
    });
  };

  const retryDetect = () => {
    setNotice(null);
    void runDetect(false);
  };

  const banner: Notice | null =
    notice ??
    (detect?.conflict.safeMode
      ? {
          title: 'Safe mode is on',
          detail:
            detect.conflict.message ??
            (detect.conflict.vendorApp
              ? `${detect.conflict.vendorApp} is running and may conflict with N/RGB. Close it before applying lighting.`
              : 'Lighting commands are paused until the conflict is resolved.'),
          retry: false,
        }
      : detect?.backendUnavailable
        ? {
            title: 'Controller not detected',
            detail:
              'The N/RGB backend is unavailable, so lighting controls are disabled.' +
              (detect.error ? ` ${detect.error}` : ''),
            retry: true,
          }
        : detect && !detect.controllerPresent
          ? {
              title: 'Controller not detected',
              detail:
                detect.statusMessage ??
                'No supported ASUS motherboard controller was found. ASUS motherboards only for now.',
              retry: true,
            }
          : null);

  const studio = (
    <div className="grid grid-cols-1 gap-6 lg:grid-cols-2 lg:items-start">
      <LightingStudio
        lighting={lighting}
        onChange={updateLighting}
        availableEffects={availableEffects}
        selectedCount={selected.length}
        applying={applying}
        applyMessage={applyMessage}
        onApply={() => void apply()}
      />
      <DeviceZones zones={hardware.zones} onToggleZone={toggleZone} />
    </div>
  );

  const content: Record<NavId, React.ReactNode> = {
    home: (
      <>
        <LedPreview lighting={lighting} lowCpu={settings.lowcpu} />
        <DeviceCards devices={hardware.devices} onToggleDevice={toggleDevice} />
        {studio}
      </>
    ),
    sync: (
      <SyncCenter
        devices={hardware.devices}
        onToggleDevice={toggleDevice}
        onSyncAll={selectAll}
      />
    ),
    studio: (
      <>
        <LedPreview lighting={lighting} lowCpu={settings.lowcpu} />
        {studio}
      </>
    ),
    compat: <Compatibility rows={hardware.compatRows} />,
    settings: (
      <SettingsPanel
        settings={settings}
        saving={settingsSaving}
        onToggle={(id, checked) => void toggleSetting(id, checked)}
      />
    ),
    about: (
      <AboutPanel
        version={version}
        firmware={detect?.firmware ?? null}
        controllerPresent={detect?.controllerPresent ?? false}
      />
    ),
  };

  return (
    <div className="flex min-h-screen">
      <Sidebar
        page={page}
        onNavigate={setPage}
        syncedCount={applied.length}
        supportedCount={hardware.controllableChannels.length}
        version={version}
      />
      <div className="flex min-w-0 flex-1 flex-col">
        <MobileNav page={page} onNavigate={setPage} />
        <main className="mx-auto flex w-full max-w-6xl flex-1 flex-col gap-6 p-5 md:p-8">
          <PageHeader
            title={PAGE_COPY[page].title}
            subtitle={PAGE_COPY[page].subtitle}
            lightingEnabled={lighting.enabled}
            onToggleLighting={toggleLighting}
          />
          {banner && (
            <div
              role="status"
              className="animate-fade-up flex flex-wrap items-center gap-3 rounded-xl border border-border bg-card p-4 shadow-card"
            >
              <ShieldAlert aria-hidden className="h-5 w-5 shrink-0 text-primary" />
              <div className="flex min-w-0 flex-1 flex-col">
                <p className="text-sm font-medium">{banner.title}</p>
                {banner.detail && (
                  <p className="text-[13px] leading-relaxed text-muted-foreground">
                    {banner.detail}
                  </p>
                )}
              </div>
              {banner.retry && (
                <button
                  type="button"
                  onClick={retryDetect}
                  className="flex h-10 shrink-0 items-center gap-2 rounded-lg border border-border px-4 text-sm transition-all duration-200 ease-out hover:border-primary/60 hover:bg-accent focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring"
                >
                  <RefreshCw aria-hidden className="h-4 w-4 text-primary" />
                  Retry detection
                </button>
              )}
            </div>
          )}
          <div key={page} className="animate-fade-up flex flex-col gap-6">
            {content[page]}
          </div>
        </main>
      </div>
    </div>
  );
}
