# Visual Tokens (Slice E)

Centralised in `Styles/Colors.xaml`. Every value is an approved
Electron HEX or an alpha of one — no new hue was invented, and
the approved HEX values are preserved exactly. New UI references
semantic roles, not raw palette names, so a state cannot quietly
borrow another state's colour. Version 0.1; Windows NOT VERIFIED.

## Semantic roles

| Role | HEX | Used for |
|---|---|---|
| `SurfaceBase` | `#0A0F1F` | app background |
| `SurfaceHeader` / `SurfaceSidebar` | `#0D1328` | header strip, sidebar |
| `SurfaceCard` | `#111834` | cards, power OFF surface |
| `SurfacePopover` | `#151D40` | popovers |
| `SurfaceSecondary` | `#1A2247` | secondary surfaces/inputs |
| `SurfaceAccent` | `#19214A` | accent surface, power ON surface |
| `BorderDefault` | `#2A2F5A` | hairline borders |
| `TextPrimary` | `#F4F5FF` | primary text |
| `TextSecondary` | `#8A90B5` | secondary text, pending/detection-only |
| `AccentPrimary` | `#8B5CF6` | primary accent, focus ring, power ON icon |
| `AccentStrong` | `#6A3CF0` | gradient dark end |
| `AccentSoft` | `#C4B5FD` | soft violet text/gradient start |
| `StatusSuccess` / `StatusVerified` | `#22C55E` | confirmed success, VERIFIED only |
| `StatusWarning` | `#F59E0B` | warnings — never success |
| `StatusError` | `#EF4444` | errors — never pending |
| `StatusPending` | `#8A90B5` | pending/PENDING CAPTURE grey — never error |
| `StatusDetectionOnly` | `#8A90B5` | detected only — never verified green |

Alpha variants (`SuccessBg/Border`, `WarningBg/Border`,
`ErrorBg/Border`, `PendingBg/Border`, `VerifiedBg/Border`,
`DetectionOnlyBg/Border`) are the same hues at 10%/40% (error
border 60% so the power error state reads at a glance). Status is
never colour alone: every state also carries its text label
(VERIFIED, PENDING CAPTURE, DETECTED ONLY, Lighting On/Off/…).

Power roles: `PowerOffBg/Border/Icon` (card / border / muted),
`PowerOnBg/Border/Icon` (accent / primary-60 / primary),
`PowerPendingBg/Border`, `PowerErrorBorder` (error-60),
`PowerUnknownBg/Border/Icon`. ON is restrained purple, never
success green and never a glow.

## Contrast notes (WCAG ratio on `SurfaceCard #111834`)

- `TextPrimary` 16.07, `TextSecondary` 5.60 — body text safe.
- `AccentSoft` 9.45, `StatusSuccess` 7.65, `StatusWarning`
  8.12, `StatusError` 4.63 — text safe on card.
- `AccentPrimary` 4.12 on card (4.50 on base) — icons, large
  text, borders and the focus ring; not small body text.
- White on `AccentStrong` 5.97, on `AccentPrimary` 4.23 — the
  primary button label is 16px Medium on the violet gradient
  whose dark end is `AccentStrong`.
- `BorderDefault` 1.37 on card — hairline separator only, never
  the sole indicator of state; labels carry the meaning.
- Disabled controls dim via template opacity (0.5; power 0.75 so
  the pending label stays legible) and always keep their reason
  in text/tooltip.

## Control scale

| Control | Height |
|---|---|
| Primary (Apply, Save profile, dialog primary) | 44 (dialog 40) |
| Secondary / dialog close | 40 |
| Small secondary | 36 |
| Chip | 32 |
| Compact icon-only | 36 / 32 |
| Inputs (TextBox/NumberBox) | 40 |
| ComboBox | 42 |
| Studio numeric/HEX inputs | 38 |
| Lighting power control | 46, min width 116, icon 21, gap 10, padding 15, radius 11, border 1 |
| ToggleSwitch | 44×24 track, 16 knob (authoritative, see POWER-STATE-MACHINE.md) |

Tokens: `PrimaryButtonHeight`, `SecondaryButtonHeight`,
`SmallControlHeight`, `ChipControlHeight`, `IconButtonSize`,
`SmallIconButtonSize`, `InputHeight`, `ComboBoxHeight`,
`ApplyButtonHeight`, `PowerControl*` in `Styles/Colors.xaml`;
styles in `Styles/Controls.xaml`.

## Motion

Hover 140ms, press 100ms, state colour 180ms, toggle 180ms,
card hover 180ms, page 220ms, dialog/expand 200ms
(`Motion*Ms` tokens). Ease-out entrances, ease-in-out state
changes, no bounce, no permanent pulse. Reduced motion
(`UISettings.AnimationsEnabled`) settles instantly everywhere,
including the power state colours and the RefreshCw spin, which
runs only during an actual refresh.

## Studio colour controls stay distinct

Brightness (software output scale), saturation (OKLCH depth),
lightness/luminance (OKLCH L), hue rotation and gamma (mid-tone
curve) are separate labelled controls with separate helpers;
none is a rename of another. Illumination Output is honestly
unavailable: disabled slider, "Not available" value, reason
shown — no fake 100%. The preview is a draft; captions say
"Draft preview · hardware off/unknown/…" versus "Confirmed on
hardware", and effect capability says "Supported by the Neuro
Engine" versus "Preview only", so draft, confirmed and verified
are never blurred.
