using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using NrgbWinUI.Models;
using NrgbWinUI.Services;
using Windows.System;
using Windows.UI.ViewManagement;

namespace NrgbWinUI.Pages;

/// <summary>
/// Preferences (every toggle does real work through SettingsStore),
/// Device setup, Diagnostics and Mouse &amp;
/// Keyboard - the Electron SettingsPanel cards with exact labels.
/// A save that cannot be verified reverts the toggle and says why.
/// Profiles live on Home (profile bar); peripheral switches
/// appear only for engine-verified control (PENDING CAPTURE devices
/// such as the MS68 / Model O class get a badge and zero writes).
/// </summary>
public sealed partial class SettingsPage : Page
{
    private bool _refreshing;
    private bool _diagnosticsBusy;
    private string? _peripheralsSignature;

    public SettingsPage()
    {
        InitializeComponent();
        Loaded += (_, _) =>
        {
            RefreshToggles();
            RefreshDiagnostics();
            RefreshPeripherals();
        };
        AppController.StateChanged += OnStateChanged;
        Unloaded += (_, _) =>
        {
            AppController.StateChanged -= OnStateChanged;
        };
        RootStack.SizeChanged += (_, e) =>
        {
            var narrow = e.NewSize.Width < 760;
            ExtraCardsGrid.ColumnDefinitions[1].Width =
                narrow ? new GridLength(0) : new GridLength(1, GridUnitType.Star);
            ExtraCardsGrid.RowDefinitions.Clear();
            if (narrow)
            {
                ExtraCardsGrid.RowDefinitions.Add(
                    new RowDefinition { Height = GridLength.Auto });
                ExtraCardsGrid.RowDefinitions.Add(
                    new RowDefinition { Height = GridLength.Auto });
            }
            Grid.SetColumn(SettingsDiagnosticsCard, narrow ? 0 : 1);
            Grid.SetRow(SettingsDiagnosticsCard, narrow ? 1 : 0);
            SettingsDiagnosticsCard.Margin = narrow
                ? new Thickness(0, 24, 0, 0) : new Thickness(0);
        };
    }

    private void OnStateChanged() => DispatcherQueue.TryEnqueue(() =>
    {
        RefreshDiagnostics();
        RefreshPeripherals();
    });

    private void RefreshToggles()
    {
        var s = SettingsStore.Current;
        _refreshing = true;
        try
        {
            if (StartupToggle.IsOn != s.Startup) StartupToggle.IsOn = s.Startup;
            if (MinimiseToggle.IsOn != s.MinimiseToTray) MinimiseToggle.IsOn = s.MinimiseToTray;
            if (RestoreToggle.IsOn != s.Restore) RestoreToggle.IsOn = s.Restore;
            if (LowCpuToggle.IsOn != s.LowCpu) LowCpuToggle.IsOn = s.LowCpu;
            if (SleepOffToggle.IsOn != s.SleepOff) SleepOffToggle.IsOn = s.SleepOff;
            if (AutoProfileToggle.IsOn != s.AutoProfile) AutoProfileToggle.IsOn = s.AutoProfile;
            if (Math.Abs(LedsBox.Value - s.LedsPerHeader) > 0.001) LedsBox.Value = s.LedsPerHeader;
        }
        finally
        {
            _refreshing = false;
        }
    }

    /// <summary>
    /// Saves a copy with one change applied. On failure the page is
    /// refreshed from the settings that are actually in force, so the
    /// toggle visibly reverts, and the reason is shown.
    /// </summary>
    private bool _saving;

    private bool SaveChange(Action<AppSettings> change,
        bool confirm = true)
    {
        if (_refreshing) return false;
        _saving = true;
        try
        {
            return SaveChangeCore(change, confirm);
        }
        finally
        {
            _saving = false;
        }
    }

    private void SetTogglesEnabled(bool enabled)
    {
        StartupToggle.IsEnabled = enabled;
        MinimiseToggle.IsEnabled = enabled;
        RestoreToggle.IsEnabled = enabled;
        LowCpuToggle.IsEnabled = enabled;
        SleepOffToggle.IsEnabled = enabled;
        AutoProfileToggle.IsEnabled = enabled;
        SaveSetupButton.IsEnabled = enabled;
    }

    private bool SaveChangeCore(Action<AppSettings> change,
        bool confirm)
    {
        var current = SettingsStore.Current;
        var next = new AppSettings
        {
            Startup = current.Startup,
            MinimiseToTray = current.MinimiseToTray,
            Restore = current.Restore,
            LowCpu = current.LowCpu,
            SleepOff = current.SleepOff,
            AutoProfile = current.AutoProfile,
            LedsPerHeader = current.LedsPerHeader
        };
        change(next);

        var saved = SettingsStore.Save(next);
        if (saved)
        {
            // Shown only after the verified save returned true
            // (startup entry read back, file written); a failed
            // save reverts the toggle and explains instead.
            PreferencesMessage.Text = "Saved.";
            PreferencesMessage.Visibility = confirm
                ? Visibility.Visible : Visibility.Collapsed;
        }
        else
        {
            PreferencesMessage.Text = SettingsStore.LastSaveError ??
                "That setting could not be verified and was reverted.";
            PreferencesMessage.Visibility = Visibility.Visible;
        }
        RefreshToggles();
        return saved;
    }

    private void Startup_Toggled(object sender, RoutedEventArgs e) =>
        SaveChange(s => s.Startup = StartupToggle.IsOn);

    private void Minimise_Toggled(object sender, RoutedEventArgs e) =>
        SaveChange(s => s.MinimiseToTray = MinimiseToggle.IsOn);

    private void Restore_Toggled(object sender, RoutedEventArgs e) =>
        SaveChange(s => s.Restore = RestoreToggle.IsOn);

    private void LowCpu_Toggled(object sender, RoutedEventArgs e) =>
        SaveChange(s => s.LowCpu = LowCpuToggle.IsOn);

    private void SleepOff_Toggled(object sender, RoutedEventArgs e) =>
        SaveChange(s => s.SleepOff = SleepOffToggle.IsOn);

    private void AutoProfile_Toggled(object sender, RoutedEventArgs e) =>
        SaveChange(s => s.AutoProfile = AutoProfileToggle.IsOn);

    private void SaveSetup_Click(object sender, RoutedEventArgs e)
    {
        if (double.IsNaN(LedsBox.Value) ||
            LedsBox.Value < 1 || LedsBox.Value > 120 ||
            Math.Abs(LedsBox.Value - Math.Round(LedsBox.Value)) > 0.001)
        {
            SetupMessage.Text =
                "LEDs per header must be a whole number from 1 to " +
                "120; nothing was saved.";
            SetupMessage.Visibility = Visibility.Visible;
            RefreshToggles();
            return;
        }
        var leds = (int)Math.Round(LedsBox.Value);

        if (SaveChange(s => s.LedsPerHeader = leds, confirm: false))
        {
            SetupMessage.Text =
                $"Saved locally. {leds} LEDs per header (one global " +
                "value for every header) will be used on the next " +
                "experimental driver apply; nothing was sent to " +
                "the hardware.";
        }
        else
        {
            SetupMessage.Text = SettingsStore.LastSaveError ??
                "Device setup could not be saved.";
        }
        SetupMessage.Visibility = Visibility.Visible;
        RefreshToggles();
    }

    private void RefreshDiagnostics()
    {
        var detect = App.State.Detect;
        var connected = detect is { Ok: true, BackendUnavailable: false };

        StatusText.Text = detect is null
            ? "Checking…"
            : detect.SafeMode ? "Safe mode"
            : connected ? "Connected" : "Not connected";
        StatusText.Foreground = Brush(connected ? "SuccessBrush" : "MutedBrush");
        StatusDot.Fill = Brush(connected ? "SuccessBrush" : "MutedBrush");

        // Device setup is a local setting only (global
        // LEDs-per-header, never sent to hardware on save), so it
        // stays usable when the backend is down.
        LedsBox.IsEnabled = true;
        SaveSetupButton.IsEnabled = true;
    }

    private async void RunDiagnostics_Click(object sender, RoutedEventArgs e) =>
        await RunBootAsync(diagnostics: true);

    private async void CheckAgain_Click(object sender, RoutedEventArgs e) =>
        await RunBootAsync(diagnostics: false);

    /// <summary>Explicit diagnostics export: click-only, local
    /// file in Documents, redacted, never uploaded. The file
    /// itself explains its contents.</summary>
    private async void ExportDiagnostics_Click(object sender, RoutedEventArgs e)
    {
        if (_diagnosticsBusy) return;
        _diagnosticsBusy = true;
        SetDiagnosticsEnabled(false);
        try
        {
            var documents = Environment.GetFolderPath(
                Environment.SpecialFolder.MyDocuments);
            var destination = Path.Combine(documents,
                $"NRGB-diagnostics-{DateTime.Now:yyyyMMdd-HHmmss}.txt");
            var written = await DiagnosticsLog.ExportAsync(destination);
            DiagnosticsMessage.Text =
                $"Diagnostics exported to {written}. It contains " +
                "redacted log lines only and was not sent anywhere.";
        }
        catch (Exception ex)
        {
            DiagnosticsMessage.Text =
                $"Diagnostics export failed: {ex.Message}";
        }
        finally
        {
            _diagnosticsBusy = false;
            SetDiagnosticsEnabled(true);
            DiagnosticsMessage.Visibility = Visibility.Visible;
        }
    }

    private async Task RunBootAsync(bool diagnostics)
    {
        if (_diagnosticsBusy) return;
        _diagnosticsBusy = true;
        SetDiagnosticsEnabled(false);
        DiagnosticsMessage.Text = diagnostics
            ? "Running diagnostics…" : "Checking again…";
        DiagnosticsMessage.Visibility = Visibility.Visible;
        try
        {
            await PageHelpers.RedetectPreservingAsync();
            var detect = App.State.Detect;
            DiagnosticsMessage.Text = detect switch
            {
                null => "No result was reported by the Neuro Engine.",
                { BackendUnavailable: true } =>
                    $"Not connected. {detect.Error ?? detect.StatusMessage ?? "Neuro Engine unavailable."}",
                _ when diagnostics =>
                    $"Connected. Controller {(detect.ControllerPresent ? "detected" : "not detected")} · " +
                    $"{detect.ControllableChannels.Count} controllable channel(s) · " +
                    $"{detect.Drivers.Count} driver(s) in inventory · " +
                    $"safe mode {(detect.SafeMode ? "on" : "off")} · " +
                    (string.IsNullOrEmpty(detect.Version)
                        ? "engine-reported version not reported."
                        : $"engine-reported version {detect.Version}."),
                _ => detect.ControllerPresent
                    ? $"Connected. {detect.ControllableChannels.Count} controllable channel(s) found."
                    : $"Connected, but no supported controller was found. " +
                      $"{detect.StatusMessage ?? ""}".Trim()
            };
        }
        catch (Exception ex)
        {
            DiagnosticsMessage.Text = $"Diagnostics failed: {ex.Message}";
        }
        finally
        {
            _diagnosticsBusy = false;
            SetDiagnosticsEnabled(true);
            RefreshDiagnostics();
        }
    }


    private void SetDiagnosticsEnabled(bool enabled)
    {
        RunDiagnosticsButton.IsEnabled = enabled;
        CheckAgainButton.IsEnabled = enabled;
        ExportDiagnosticsButton.IsEnabled = enabled;
    }

    // ---------- Lighting profiles (Electron ProfilesCard) ----------

    private static List<NamedDevice> PresentPeripherals() =>
        // Category-grouped in PageHelpers: motherboard and RAM
        // never appear in Mouse & Keyboard, and no row borrows
        // the keyboard icon by default.
        PageHelpers.PeripheralDevices();

    private static string PeripheralCategory(NamedDevice device)
    {
        // Engine category first (keyboard/mouse/headset/mousepad);
        // name is only a fallback for uncategorised rows.
        var category = PageHelpers.PeripheralCategory(device);
        return category switch
        {
            "keyboard" => "Keyboard",
            "mouse" => "Mouse",
            "headset" => "Headset",
            "mousepad" => "Mousepad",
            _ => "Peripheral"
        };
    }

    private static bool IsPendingCaptureClass(string name) =>
        name.Contains("MS68", StringComparison.OrdinalIgnoreCase) ||
        name.Contains("Model O", StringComparison.OrdinalIgnoreCase) ||
        name.Contains("Razer", StringComparison.OrdinalIgnoreCase);

    private void RefreshPeripherals()
    {
        var peripherals = PresentPeripherals();
        // StateChanged fires often; rebuilding identical rows
        // each time flickers for no visible change.
        var signature = string.Join(",", peripherals.Select(
            d => $"{d.Name}:{d.Category}:{d.Detail}:{d.Status}"));
        if (signature == _peripheralsSignature) return;
        _peripheralsSignature = signature;
        PeripheralListPanel.Children.Clear();
        PeripheralsEmptyText.Visibility = peripherals.Count == 0
            ? Visibility.Visible : Visibility.Collapsed;
        if (peripherals.Count == 0) return;

        // No peripheral control is offered in this build: the
        // only VERIFIED write path is the ASUS motherboard
        // controller, and MS68 / Model O class devices are
        // PENDING CAPTURE with zero writes. Detection is shown
        // honestly; no toggle can select a channel the safety
        // gate would refuse. The grouped "peripherals" channel
        // is therefore never selected from here.
        const bool controllable = false;

        var first = true;
        foreach (var peripheral in peripherals)
        {
            if (!first)
                PeripheralListPanel.Children.Add(new Border
                {
                    Height = 1,
                    Margin = new Thickness(60, 0, 0, 0),
                    Background = Brush("BorderBrush")
                });
            first = false;

            var pending = IsPendingCaptureClass(peripheral.Name) && !controllable;
            var status = peripheral.Detail.Trim().ToLowerInvariant()
                .Replace('_', '-').Replace(' ', '-');
            var badge = controllable ? "VERIFIED"
                : pending ? "PENDING CAPTURE"
                : status is "detected-only" or "detected" ? "DETECTED ONLY"
                : status == "unsupported" ? "UNSUPPORTED"
                : status == "compatible" ? "COMPATIBLE"
                : status == "experimental" ? "EXPERIMENTAL"
                : "NOT VERIFIED";
            var note = controllable
                ? "Lighting control verified by the Neuro Engine."
                : pending
                    ? "Waiting for a hardware capture before lighting control " +
                      "can be used. No writes are sent to this device."
                    : status == "unsupported"
                        ? "DETECTED ONLY — lighting control is not supported for this device yet."
                        : "DETECTED ONLY — the Neuro Engine can see this device but cannot control its lighting yet.";

            var grid = new Grid
            {
                ColumnSpacing = 16,
                MinHeight = 72,
                Padding = new Thickness(0, 14, 0, 14)
            };
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
            grid.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(1, GridUnitType.Star) });
            grid.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(168) });

            var category = PeripheralCategory(peripheral);
            // 44px icon tile, icon centred, matching the Home
            // peripheral trio so the right-hand badge column
            // lines up on every row.
            var tile = new Border
            {
                Width = 44,
                Height = 44,
                CornerRadius = new CornerRadius(12),
                Background = Brush("SecondaryBrush"),
                BorderBrush = Brush("BorderBrush"),
                BorderThickness = new Thickness(1),
                VerticalAlignment = VerticalAlignment.Center,
                Child = PageHelpers.Icon(
                    category == "Mouse" ? PageHelpers.MouseIcon
                    : category == "Headset" ? PageHelpers.HeadphonesIcon
                    : category == "Mousepad"
                        ? PageHelpers.RectangleHorizontalIcon
                        : PageHelpers.KeyboardIcon,
                    24,
                    Brush(controllable ? "PrimaryBrush" : "MutedBrush"),
                    1.5)
            };
            Grid.SetColumn(tile, 0);
            grid.Children.Add(tile);

            var texts = new StackPanel
            {
                Spacing = 2,
                VerticalAlignment = VerticalAlignment.Center
            };
            texts.Children.Add(new TextBlock
            {
                Text = peripheral.Name,
                FontSize = 16,
                LineHeight = 21,
                FontWeight = FontWeights.Medium,
                Foreground = Brush("TextBrush"),
                TextWrapping = TextWrapping.Wrap
            });
            texts.Children.Add(new TextBlock
            {
                Text = $"{category} · {note}",
                FontSize = 13,
                LineHeight = 20,
                Foreground = Brush("MutedBrush"),
                TextWrapping = TextWrapping.Wrap
            });
            Grid.SetColumn(texts, 1);
            grid.Children.Add(texts);

            // Badge pill: full radius. PENDING CAPTURE is grey
            // (muted alpha bg/border, zero writes); EXPERIMENTAL
            // amber; green only when VERIFIED.
            var (badgeBg, badgeBorder, badgeBrush) = badge switch
            {
                "VERIFIED" => (
                    new SolidColorBrush(Windows.UI.Color.FromArgb(26, 34, 197, 94)),
                    new SolidColorBrush(Windows.UI.Color.FromArgb(102, 34, 197, 94)),
                    Brush("SuccessBrush")),
                "EXPERIMENTAL" => (
                    new SolidColorBrush(Windows.UI.Color.FromArgb(26, 251, 191, 36)),
                    new SolidColorBrush(Windows.UI.Color.FromArgb(128, 251, 191, 36)),
                    new SolidColorBrush(Windows.UI.Color.FromArgb(255, 252, 211, 77))),
                _ => (Brush("PendingBadgeBgBrush"),
                    Brush("PendingBadgeBorderBrush"),
                    Brush("MutedBrush"))
            };
            var pill = new Border
            {
                CornerRadius = new CornerRadius(8),
                BorderThickness = new Thickness(1),
                BorderBrush = badgeBorder,
                Background = badgeBg,
                Padding = new Thickness(12, 4, 12, 4),
                MinHeight = 26,
                HorizontalAlignment = HorizontalAlignment.Right,
                VerticalAlignment = VerticalAlignment.Center,
                Child = new TextBlock
                {
                    Text = badge,
                    FontSize = 12,
                    LineHeight = 16,
                    FontWeight = FontWeights.Medium,
                    Foreground = badgeBrush,
                    TextAlignment = TextAlignment.Center,
                    HorizontalAlignment = HorizontalAlignment.Center,
                    VerticalAlignment = VerticalAlignment.Center
                }
            };
            Grid.SetColumn(pill, 2);
            grid.Children.Add(pill);

            PeripheralListPanel.Children.Add(grid);
        }
    }

    /// <summary>180ms ease-out status fade, respecting reduced
    /// motion; completion always settles opacity to 1.</summary>
    internal static void FadeIn(UIElement element)
    {
        try
        {
            if (!new UISettings().AnimationsEnabled) return;
        }
        catch { /* animation is decoration */ }
        var fade = new DoubleAnimationUsingKeyFrames();
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero), Value = 0
        });
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(180)),
            Value = 1,
            KeySpline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.01, 0), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) }
        });
        Storyboard.SetTarget(fade, element);
        Storyboard.SetTargetProperty(fade, "Opacity");
        var sb = new Storyboard();
        sb.Children.Add(fade);
        sb.Completed += (_, _) => element.Opacity = 1;
        sb.Begin();
    }

    private static Brush Brush(string key) =>
        (Brush)Application.Current.Resources[key];
}
