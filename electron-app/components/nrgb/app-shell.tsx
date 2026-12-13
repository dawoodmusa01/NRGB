'use client';

import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import dynamic from 'next/dynamic';
import { RefreshCw, ShieldAlert } from 'lucide-react';
import {
  EFFECTS,
  INITIAL_LIGHTING,
  PAGE_COPY,
  availableEffectIds,
  backendEffectName,
  buildHardwareView,
  buildPowerOffPayload,
  deselectRestoreChannels,
  effectUsesGradient,
  lightingMatchesSnapshot,
  patchChangesAppliedLighting,
  powerOffChannels,
  resolvePowerOnAction,
  type AppliedSnapshot,
  type LastApplied,
  type LightingState,
  type NavId,
  type PeripheralView,
} from '@/lib/nrgb-data';
import { WindowControls } from './window-controls';
import {
  APP_VERSION,
  DEFAULT_SETTINGS,
  applyBackend,
  customApplyBackend,
  detectBackend,
  getSettingsBackend,
  profileApplyBackend,
  profileListBackend,
  profileLoadBackend,
  peripheralApplyBackend,
  profileSaveBackend,
  restoreBackend,
  setSettingsBackend,
  type DetectResult,
  type NrgbSettings,
  type SettingsResult,
} from '@/lib/nrgb-backend';
import { MobileNav, Sidebar } from './sidebar';
import { PageHeader } from './page-header';
import { LedPreview } from './led-preview';
import { DeviceCards } from './device-cards';
import { LightingStudio } from './lighting-studio';
import { DeviceZones } from './device-zones';
import { SplashScreen } from './splash-screen';
// Secondary pages load lazily: the dashboard path does not pay for
// Sync/Compatibility/Settings/About code until one is opened.
const SyncCenter = dynamic(
  () => import('./secondary-pages').then((m) => m.SyncCenter),
  { ssr: false },
);
const Compatibility = dynamic(
  () => import('./secondary-pages').then((m) => m.Compatibility),
  { ssr: false },
);
const SettingsPanel = dynamic(
  () => import('./secondary-pages').then((m) => m.SettingsPanel),
  { ssr: false },
);
const AboutPanel = dynamic(
  () => import('./secondary-pages').then((m) => m.AboutPanel),
  { ssr: false },
);

type Notice = { title: string; detail: string | null; retry: boolean };

export function AppShell() {
  const [page, setPage] = useState<NavId>('home');
  const [lighting, setLighting] = useState<LightingState>(INITIAL_LIGHTING);
  const [detect, setDetect] = useState<DetectResult | null>(null);
  const [selected, setSelected] = useState<string[]>([]);
  const [applied, setApplied] = useState<string[]>([]);
  // What the hardware was last confirmed to show (lighting +
  // channels). The preview caption and the header-unselect restore
  // union read this, so neither claims "Synced" for settings or
  // channels the hardware does not currently show.
  const [appliedSnapshot, setAppliedSnapshot] =
    useState<AppliedSnapshot | null>(null);
  const [applying, setApplying] = useState(false);
  const [applyMessage, setApplyMessage] = useState<string | null>(null);
  const [notice, setNotice] = useState<Notice | null>(null);
  const [settings, setSettings] = useState<NrgbSettings>(DEFAULT_SETTINGS);
  const [settingsSaving, setSettingsSaving] = useState(false);
  const [detecting, setDetecting] = useState(false);
  // Startup splash: shown until settings + hardware detection have
  // genuinely finished; status names the real step in progress.
  const [bootStatus, setBootStatus] = useState('Initializing Neuro Engine');
  const [bootError, setBootError] = useState<string | null>(null);
  const [bootReady, setBootReady] = useState(false);
  const [splashGone, setSplashGone] = useState(false);
  const [bootAttempt, setBootAttempt] = useState(0);
  const [powerBusy, setPowerBusy] = useState(false);
  const applyMessageTimer = useRef<number | null>(null);
  const restoreAttempted = useRef(false);
  const detectingRef = useRef(false);
  // Bumped whenever the user changes lighting/selection, so an apply
  // that was already in flight cannot mark channels "Synced" against
  // settings the hardware never received.
  const generationRef = useRef(0);
  // Last payload the backend confirmed, so the power toggle can put
  // exactly that back after turning the lights off. The off payload
  // itself never replaces it.
  const lastAppliedRef = useRef<LastApplied | null>(null);
  // Studio settings changed while the lights were off: turning back
  // on must apply those, not resurrect the older confirmed payload.
  const settingsChangedWhileOffRef = useRef(false);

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

  useEffect(
    () => () => {
      if (applyMessageTimer.current !== null) {
        window.clearTimeout(applyMessageTimer.current);
      }
    },
    [],
  );

  const runDetectInternal = useCallback(async (selectAllControllable: boolean) => {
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
    setAppliedSnapshot((current) => {
      if (!current) return current;
      const channels = current.channels.filter((channel) =>
        view.controllableChannels.includes(channel),
      );
      return channels.length > 0 ? { ...current, channels } : null;
    });
    const effects = availableEffectIds(result.effects);
    setLighting((current) =>
      effects.length > 0 && !effects.includes(current.effect)
        ? { ...current, effect: effects[0] }
        : current,
    );
    return result;
  }, []);

  const runDetect = useCallback(async (selectAllControllable: boolean) => {
    // One detect at a time: repeats would only queue behind each
    // other in the main process's serial command chain.
    if (detectingRef.current) return null;
    detectingRef.current = true;
    setDetecting(true);
    try {
      return await runDetectInternal(selectAllControllable);
    } finally {
      detectingRef.current = false;
      setDetecting(false);
    }
  }, []);

  // Real hardware state on open — no dummy devices before this resolves.
  // Settings load alongside; with "Restore last effect" ON, the saved
  // "last" profile is applied exactly once and the applied state comes
  // from the backend's real answer.
  useEffect(() => {
    if (!bootReady) return;
    const timer = window.setTimeout(() => setSplashGone(true), 340);
    return () => window.clearTimeout(timer);
  }, [bootReady]);

  useEffect(() => {
    let cancelled = false;
    void (async () => {
      let settingsResult: SettingsResult;
      let detectResult: DetectResult | null;
      try {
        setBootStatus('Initializing Neuro Engine');
        settingsResult = await getSettingsBackend();
        if (cancelled) return;
        setBootStatus('Detecting hardware');
        detectResult = await runDetect(true);
        if (cancelled) return;
      } catch (err) {
        if (!cancelled) {
          setBootError(
            err instanceof Error ? err.message : 'Startup failed unexpectedly.',
          );
        }
        return;
      }
      setBootStatus('Preparing dashboard');
      setBootReady(true);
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
      // The user already changed or applied lighting while detection
      // was running — their action wins over the saved profile.
      if (generationRef.current !== 0) return;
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
      if (cancelled || generationRef.current !== 0) return;
      let restoredLighting: LightingState | null = null;
      if (loaded.ok && loaded.profile) {
        const profile = loaded.profile;
        const effectId = EFFECTS.find(
          (effect) =>
            effect.id === profile.effect ||
            backendEffectName(effect.id, detectResult?.effects ?? []) === profile.effect,
        )?.id;
        const profileStops =
          profile.colors.length >= 2
            ? profile.colors
                .filter((c) => /^#[0-9a-fA-F]{6}$/.test(c))
                .map((c) => c.toLowerCase())
                .slice(0, 8)
            : [];
        const gradientEffect =
          effectId !== undefined && effectUsesGradient(effectId);
        restoredLighting = {
          ...INITIAL_LIGHTING,
          ...(profileStops.length >= 2
            ? {
                studioMode: gradientEffect
                  ? ('effect' as const)
                  : ('custom' as const),
                gradientStops: profileStops,
              }
            : {}),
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
          ...(profile.saturation !== null
            ? { saturation: Math.min(100, Math.max(0, Math.round(profile.saturation))) }
            : {}),
          ...(profile.illumination !== null
            ? {
                illumination: Math.min(
                  100,
                  Math.max(0, Math.round(profile.illumination)),
                ),
              }
            : {}),
        };
        setLighting(restoredLighting);
      }

      if (generationRef.current !== 0) return;
      const result = await profileApplyBackend('last');
      if (cancelled) return;
      if (result.ok) {
        if (loaded.ok && loaded.profile) {
          const profile = loaded.profile;
          const stops = profile.colors
            .filter((c) => /^#[0-9a-fA-F]{6}$/.test(c))
            .slice(0, 8);
          if (stops.length >= 2) {
            lastAppliedRef.current = {
              kind: 'custom',
              payload: {
                channels: result.appliedChannels,
                effect: profile.effect ?? 'custom',
                colors: stops,
                brightness: profile.brightness ?? INITIAL_LIGHTING.brightness,
                speed: profile.speed ?? INITIAL_LIGHTING.speed,
                saturation: profile.saturation ?? INITIAL_LIGHTING.saturation,
                illumination:
                  profile.illumination ?? INITIAL_LIGHTING.illumination,
              },
            };
          } else if (profile.effect) {
            lastAppliedRef.current = {
              kind: 'effect',
              payload: {
                channels: result.appliedChannels,
                effect: profile.effect,
                color: profile.color ?? INITIAL_LIGHTING.color,
                brightness: profile.brightness ?? INITIAL_LIGHTING.brightness,
                speed: profile.speed ?? INITIAL_LIGHTING.speed,
                saturation: profile.saturation ?? INITIAL_LIGHTING.saturation,
                illumination:
                  profile.illumination ?? INITIAL_LIGHTING.illumination,
              },
            };
          }
        }
        setApplied(result.appliedChannels);
        if (restoredLighting) {
          setAppliedSnapshot({
            lighting: restoredLighting,
            channels: result.appliedChannels,
          });
        }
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
  }, [runDetect, bootAttempt]);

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

  const updateLighting = useCallback(
    (patch: Partial<LightingState>) => {
    const changed = (Object.keys(patch) as (keyof LightingState)[]).some(
      (key) => patch[key] !== undefined && patch[key] !== lighting[key],
    );
    if (changed) generationRef.current += 1;
    setLighting((l) => ({ ...l, ...patch }));
    // The hardware still shows the old settings, so "Synced" no longer
    // describes the current selection until the next successful apply
    // — but only when the patch changes what is actually lit (a colour
    // picked during Rainbow is a stored preference, not a desync).
      if (patchChangesAppliedLighting(lighting, patch)) {
        setApplied([]);
        if (!lighting.enabled) settingsChangedWhileOffRef.current = true;
      }
    },
    [lighting],
  );

  const restoreChannels = useCallback(async (channels: string[]) => {
    if (channels.length === 0) return true;
    const result = await restoreBackend(channels);
    if (result.ok) {
      setApplied((current) => current.filter((channel) => !channels.includes(channel)));
      setAppliedSnapshot((current) => {
        if (!current) return current;
        const remaining = current.channels.filter(
          (channel) => !channels.includes(channel),
        );
        return remaining.length > 0
          ? { ...current, channels: remaining }
          : null;
      });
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
      generationRef.current += 1;
      setSelected((current) => current.filter((channel) => !channels.includes(channel)));
      // Restore union: applied list + snapshot channels, so a
      // channel the snapshot lit is handed back even after a
      // settings change cleared its "Synced" label.
      const synced = deselectRestoreChannels(
        channels,
        Array.from(appliedSet),
        appliedSnapshot,
      );
      if (synced.length > 0) {
        void restoreChannels(synced).then((restored) => {
          if (restored) {
            // Handed back for good: the power toggle must not switch
            // these channels off or later re-apply them again.
            if (lastAppliedRef.current) {
              const last = lastAppliedRef.current;
              lastAppliedRef.current = {
                ...last,
                payload: {
                  ...last.payload,
                  channels: last.payload.channels.filter(
                    (channel) => !synced.includes(channel),
                  ),
                },
              } as LastApplied;
            }
          } else {
            // The restore really failed, so those channels are still
            // lit with the synced effect — select them again instead
            // of pretending they were handed back.
            setSelected((current) => Array.from(new Set([...current, ...synced])));
          }
        });
      }
    },
    [appliedSet, appliedSnapshot, restoreChannels],
  );

  const selectChannels = useCallback((channels: string[]) => {
    generationRef.current += 1;
    setSelected((current) => Array.from(new Set([...current, ...channels])));
  }, []);

  const toggleDevice = useCallback(
    (id: string) => {
    const device = hardware.devices.find((d) => d.id === id);
    if (!device || !device.supported) return;
      if (device.enabled) {
        deselectChannels(device.channels);
      } else {
        selectChannels(device.channels);
      }
    },
    [hardware.devices, deselectChannels, selectChannels],
  );

  // Hub "Apply colour": make sure the grouped peripheral channel
  // is part of the next apply, then go straight to the studio.
  const openStudioForPeripherals = useCallback(() => {
    const device = hardware.devices.find((d) => d.id === 'peripherals');
    if (device?.supported && !selectedSet.has('peripherals')) {
      selectChannels(device.channels);
    }
    setPage('studio');
  }, [hardware.devices, selectedSet, selectChannels]);

  // Hub "Apply colour" for Razer: current colour/brightness seedha
  // official Chroma SDK se. Synapse band ho to backend saaf error
  // deta hai; success sirf backend confirmation par.
  const applyPeripheralColour = useCallback(
    async (peripheral: PeripheralView) => {
      if (
        peripheral.category !== 'keyboard' &&
        peripheral.category !== 'mouse' &&
        peripheral.category !== 'headset' &&
        peripheral.category !== 'mousepad'
      ) {
        return;
      }
      const result = await peripheralApplyBackend({
        category: peripheral.category,
        effect: lighting.enabled ? 'static' : 'off',
        color: lighting.color,
        brightness: lighting.brightness,
      });
      if (result.ok) {
        setNotice(null);
        showApplyMessage(
          `Colour applied to ${peripheral.name} via Razer Chroma SDK.`,
        );
      } else {
        setNotice({
          title: `Could not apply colour to ${peripheral.name}`,
          detail:
            result.error ??
            'Razer Chroma SDK did not confirm the change. Is Razer Synapse running?',
          retry: false,
        });
      }
    },
    [lighting.brightness, lighting.color, lighting.enabled, showApplyMessage],
  );

  const toggleZone = useCallback(
    (channels: string[]) => {
      if (channels.length === 0) return;
      if (channels.every((channel) => selectedSet.has(channel))) {
        deselectChannels(channels);
      } else {
        selectChannels(channels);
      }
    },
    [selectedSet, deselectChannels, selectChannels],
  );

  const selectAll = useCallback(() => {
    generationRef.current += 1;
    setSelected(hardware.controllableChannels);
  }, [hardware.controllableChannels]);

  /**
   * Master power. OFF applies a real lights-off payload (effect
   * 'off', black, brightness 0) to the selected/controllable
   * channels — never a restore, which would hand the channels back
   * to their previous/firmware lighting (rainbow) and leave them
   * lit. ON re-applies the last backend-confirmed payload. The
   * switch flips optimistically but only stays flipped on backend
   * confirmation: a failed off flips it back on (hardware still
   * lit), a failed on flips it back off (hardware still dark).
   */
  const toggleLighting = async () => {
    if (powerBusy || applying) return;
    const nextEnabled = !lighting.enabled;
    generationRef.current += 1;
    setLighting((l) => ({ ...l, enabled: nextEnabled }));
    setNotice(null);
    if (!nextEnabled) {
      const channels = powerOffChannels(
        selected,
        applied,
        lastAppliedRef.current?.payload.channels ?? [],
        hardware.controllableChannels,
      );
      if (channels.length === 0) {
        // Nothing controllable to switch off — claiming "disabled"
        // would be a lie while the firmware lighting stays lit.
        setLighting((l) => ({ ...l, enabled: true }));
        setNotice({
          title: 'Could not turn the lighting off',
          detail: 'No controllable lighting channels are available right now.',
          retry: detect?.backendUnavailable === true,
        });
        return;
      }
      setPowerBusy(true);
      try {
        const result = await applyBackend(buildPowerOffPayload(channels));
        if (result.ok) {
          // Confirmed off (skipped channels have no lights to be
          // lit): nothing is synced-lit anymore. lastAppliedRef is
          // kept untouched so ON can put the real payload back.
          setApplied([]);
          setAppliedSnapshot(null);
          return;
        }
        // Partial confirmation still counts for those channels;
        // the rest are still lit, so the switch goes back on.
        if (result.appliedChannels.length > 0) {
          setApplied((current) =>
            current.filter((channel) => !result.appliedChannels.includes(channel)),
          );
          setAppliedSnapshot((current) => {
            if (!current) return current;
            const remaining = current.channels.filter(
              (channel) => !result.appliedChannels.includes(channel),
            );
            return remaining.length > 0
              ? { ...current, channels: remaining }
              : null;
          });
        }
        setLighting((l) => ({ ...l, enabled: true }));
        setNotice({
          title: 'Could not turn the lighting off',
          detail: result.error,
          retry: result.backendUnavailable === true,
        });
      } finally {
        setPowerBusy(false);
      }
      return;
    }
    const action = resolvePowerOnAction({
      lastApplied: lastAppliedRef.current,
      lighting,
      backendEffects: detect?.effects ?? [],
      selected,
      controllableChannels: hardware.controllableChannels,
      settingsChangedWhileOff: settingsChangedWhileOffRef.current,
    });
    // Nothing honest to re-apply (no controllable channel, or the
    // effect is not offered): just enable, manual Apply decides.
    if (!action) return;
    setPowerBusy(true);
    try {
      const result =
        action.kind === 'custom'
          ? await customApplyBackend(action.payload)
          : await applyBackend(action.payload);
      if (result.ok) {
        lastAppliedRef.current = {
          ...action,
          payload: { ...action.payload, channels: result.appliedChannels },
        } as LastApplied;
        settingsChangedWhileOffRef.current = false;
        setApplied(result.appliedChannels);
        setAppliedSnapshot((current) => ({
          lighting: current?.lighting ?? lighting,
          channels: result.appliedChannels,
        }));
        showApplyMessage(
          `Applied to ${result.appliedChannels.length} channel${result.appliedChannels.length === 1 ? '' : 's'}`,
        );
        return;
      }
      if (result.appliedChannels.length > 0) {
        // Some channels really lit again: stay enabled, mark only
        // those synced, and say the rest did not happen.
        setApplied(result.appliedChannels);
      } else {
        setLighting((l) => ({ ...l, enabled: false }));
      }
      setNotice({
        title: 'Could not turn the lighting back on',
        detail: result.error,
        retry: result.backendUnavailable === true,
      });
    } finally {
      setPowerBusy(false);
    }
  };

  const apply = useCallback(async () => {
    if (applying || selected.length === 0) return;
    const custom = lighting.studioMode === 'custom';
    const effectName = custom
      ? null
      : backendEffectName(lighting.effect, detect?.effects ?? []);
    if (!custom && effectName === null) {
      showApplyMessage('Effect not supported');
      setNotice({
        title: 'This effect is not offered by the Neuro Engine',
        detail: 'Pick one of the available effects and apply again.',
        retry: false,
      });
      return;
    }
    setApplying(true);
    setNotice(null);
    const generation = generationRef.current;
    const appliedLighting: LightingState = {
      ...lighting,
      gradientStops: [...lighting.gradientStops],
    };
    // Raw colour/stops plus saturation/illumination: the backend
    // applies the transform once (renderer or EC36 path), and the
    // preview shows that same transform — no double-baking.
    const action: LastApplied =
      custom || effectUsesGradient(lighting.effect)
        ? {
            kind: 'custom',
            payload: {
              channels: selected,
              effect: custom ? 'custom' : (effectName as string),
              colors: lighting.gradientStops.slice(0, 8),
              brightness: lighting.brightness,
              speed: lighting.speed,
              saturation: lighting.saturation,
              illumination: lighting.illumination,
            },
          }
        : {
            kind: 'effect',
            payload: {
              channels: selected,
              effect: effectName as string,
              color: lighting.color,
              brightness: lighting.brightness,
              speed: lighting.speed,
              saturation: lighting.saturation,
              illumination: lighting.illumination,
            },
          };
    const result =
      action.kind === 'custom'
        ? await customApplyBackend(action.payload)
        : await applyBackend(action.payload);
    setApplying(false);
    // Settings/selection changed while the Neuro Engine was writing:
    // the write still happened, but it no longer matches what the UI
    // shows, so nothing may be marked synced against it.
    const unchanged = generationRef.current === generation;
    if (result.ok) {
      // Only channels the Neuro Engine actually wrote count as
      // synced; skipped ones (no lights on that channel) never do,
      // and a partial apply is not a failure banner.
      const appliedChannels = result.appliedChannels;
      lastAppliedRef.current = {
        ...action,
        payload: { ...action.payload, channels: appliedChannels },
      } as LastApplied;
      settingsChangedWhileOffRef.current = false;
      setAppliedSnapshot({
        lighting: appliedLighting,
        channels: appliedChannels,
      });
      if (unchanged) setApplied(appliedChannels);
      if (unchanged && result.skippedChannels.length > 0) {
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
        void profileSaveBackend(
          action.kind === 'custom'
            ? {
                name: 'last',
                channels: appliedChannels,
                effect: action.payload.effect,
                colors: action.payload.colors,
                brightness: action.payload.brightness,
                speed: action.payload.speed,
                saturation: action.payload.saturation,
                illumination: action.payload.illumination,
              }
            : {
                name: 'last',
                channels: appliedChannels,
                effect: action.payload.effect,
                color: action.payload.color,
                brightness: action.payload.brightness,
                speed: action.payload.speed,
                saturation: action.payload.saturation,
                illumination: action.payload.illumination,
              },
        ).then((saved) => {
          if (!saved.ok) console.error('Could not save last profile:', saved.error);
        });
      }
      const resultSafeMode = 'safeMode' in result && result.safeMode === true;
      const resultHalted = 'halted' in result && result.halted === true;
      if (resultSafeMode || resultHalted) {
        setNotice({
          title: resultHalted ? 'Lighting control halted' : 'Safe mode is on',
          detail: result.error,
          retry: false,
        });
      }
      return;
    }
    if (unchanged && result.appliedChannels.length > 0) {
      setApplied((current) => Array.from(new Set([...current, ...result.appliedChannels])));
      setAppliedSnapshot({
        lighting: appliedLighting,
        channels: result.appliedChannels,
      });
    }
    showApplyMessage('Apply failed');
    const safeMode = 'safeMode' in result && result.safeMode === true;
    const halted = 'halted' in result && result.halted === true;
    setNotice({
      title: halted
        ? 'Lighting control halted'
        : safeMode
          ? 'Safe mode blocked the apply'
          : 'Could not apply lighting',
      detail: result.error,
      retry: result.backendUnavailable === true,
    });
  }, [applying, selected, lighting, detect, showApplyMessage]);

  const retryDetect = () => {
    setNotice(null);
    void runDetect(false);
  };

  // A profile applied from Settings really lit these channels, so
  // studio state, selection and the synced snapshot all move to the
  // profile the backend confirmed — the caption stays truthful.
  const handleProfileApplied = useCallback(
    (restored: LightingState, channels: string[]) => {
      generationRef.current += 1;
      setLighting(restored);
      setSelected(channels);
      setApplied(channels);
      setAppliedSnapshot({ lighting: restored, channels });
    },
    [],
  );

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
              'The Neuro Engine is unavailable, so lighting controls are disabled.' +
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

  const previewSynced =
    selected.length > 0 &&
    selected.every((channel) => appliedSet.has(channel)) &&
    lightingMatchesSnapshot(lighting, appliedSnapshot);

  const studio = (
    <div className="grid grid-cols-1 gap-6 lg:grid-cols-2 lg:items-start">
      <LightingStudio
        lighting={lighting}
        onChange={updateLighting}
        availableEffects={availableEffects}
        selectedCount={selected.length}
        applying={applying}
        applyMessage={applyMessage}
        onApply={apply}
      />
      <DeviceZones zones={hardware.zones} onToggleZone={toggleZone} />
    </div>
  );

  const renderPage = (): React.ReactNode => {
    switch (page) {
      case 'home':
        return (
          <>
            <LedPreview
              lighting={lighting}
              lowCpu={settings.lowcpu}
              selectedCount={selected.length}
              synced={previewSynced}
            />
            <DeviceCards
              devices={hardware.devices}
              onToggleDevice={toggleDevice}
              peripherals={hardware.peripherals}
              peripheralSync={{
                selected: selectedSet.has('peripherals'),
                applied: appliedSet.has('peripherals'),
              }}
              onOpenStudio={openStudioForPeripherals}
              onApplyPeripheral={applyPeripheralColour}
            />
            {studio}
          </>
        );
      case 'sync':
        return (
          <SyncCenter
            devices={hardware.devices}
            onToggleDevice={toggleDevice}
            onSyncAll={selectAll}
          />
        );
      case 'studio':
        return (
          <>
            <LedPreview
              lighting={lighting}
              lowCpu={settings.lowcpu}
              selectedCount={selected.length}
              synced={previewSynced}
            />
            {studio}
          </>
        );
      case 'compat':
        return (
          <Compatibility
            rows={hardware.compatRows}
            boardProfiles={hardware.boardProfiles}
            adapters={hardware.adapters}
          />
        );
      case 'settings':
        return (
          <SettingsPanel
            settings={settings}
            saving={settingsSaving}
            onToggle={(id, checked) => void toggleSetting(id, checked)}
            peripherals={hardware.peripherals}
            peripheralsEnabled={
              hardware.devices.find((device) => device.id === 'peripherals')
                ?.enabled ?? false
            }
            onTogglePeripherals={() => toggleDevice('peripherals')}
            lighting={lighting}
            selectedChannels={selected}
            backendEffects={detect?.effects ?? []}
            onProfileApplied={handleProfileApplied}
          />
        );
      case 'about':
        return (
          <AboutPanel
            version={version}
            firmware={detect?.firmware ?? null}
            controllerPresent={detect?.controllerPresent ?? false}
          />
        );
    }
  };

  return (
    <div className="flex min-h-screen flex-col">
      {!splashGone && (
        <SplashScreen
          leaving={bootReady}
          state={
            bootError
              ? {
                  kind: 'error',
                  message: bootError,
                  onRetry: () => {
                    setBootError(null);
                    setBootAttempt((n) => n + 1);
                  },
                }
              : { kind: 'loading', status: bootStatus }
          }
        />
      )}
      {/* Custom titlebar drag strip; the minimise/maximise/close
          boxes sit flush in the top-right corner (WindowControls,
          fixed above the splash too). Right padding keeps the
          title clear of the three boxes. */}
      <WindowControls />
      <header className="titlebar-drag sticky top-0 z-40 flex h-10 shrink-0 items-center gap-2 bg-sidebar pl-4 pr-[150px]">
        <span aria-hidden className="font-black italic tracking-tight text-primary">
          N/
        </span>
        <span className="text-sm font-semibold tracking-tight">N/RGB</span>
        <span className="hidden text-xs text-muted-foreground sm:inline">
          Neuro Engine
        </span>
      </header>
      <div className="flex min-h-0 flex-1">
      <Sidebar
        page={page}
        onNavigate={setPage}
        syncedCount={applied.length}
        supportedCount={hardware.controllableChannels.length}
        version={version}
        lighting={lighting}
        selectedCount={selected.length}
        previewSynced={previewSynced}
        lowCpu={settings.lowcpu}
      />
      <div className="flex min-w-0 flex-1 flex-col">
        <MobileNav page={page} onNavigate={setPage} />
        <main className="mx-auto flex w-full max-w-6xl flex-1 flex-col gap-6 p-5 md:p-8">
          <PageHeader
            title={PAGE_COPY[page].title}
            subtitle={PAGE_COPY[page].subtitle}
            lightingEnabled={lighting.enabled}
            onToggleLighting={() => void toggleLighting()}
            toggleDisabled={powerBusy || applying}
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
                  disabled={detecting}
                  className="flex h-10 shrink-0 items-center gap-2 rounded-lg border border-border px-4 text-sm transition-all duration-200 ease-out hover:border-primary/60 hover:bg-accent focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-ring disabled:cursor-not-allowed disabled:opacity-50 disabled:hover:border-border disabled:hover:bg-transparent"
                >
                  <RefreshCw aria-hidden className="h-4 w-4 text-primary" />
                  Retry detection
                </button>
              )}
            </div>
          )}
          <div key={page} className="animate-fade-up flex flex-col gap-6">
            {renderPage()}
          </div>
        </main>
      </div>
      </div>
    </div>
  );
}
