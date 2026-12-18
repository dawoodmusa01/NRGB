using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Shapes;
using NrgbWinUI.Models;
using NrgbWinUI.Services;
using Windows.UI;

namespace NrgbWinUI.Pages;

/// <summary>
/// Detected hardware first with honest support labels. The
/// Driver Center and the Lighting drivers card were removed
/// (Dawood, 2026-12-17): no driver apply surface remains. The
/// unsupported
/// catalogue (board profiles + vendor adapters) stays collapsed,
/// and diagnostics ask the engine only when clicked.
/// </summary>
public sealed partial class CompatibilityPage : Page
{
    private sealed class ZoneOption
    {
        public required string Id;
        public string Display => PageHelpers.ZoneDisplayName(Id);
        public override string ToString() => Display;
    }


    private string? _message;
    private bool _catalogueOpen;
    private bool _cataloguePanelShown;
    private DeviceCategory? _intelCategoryFilter;
    private string _intelManufacturerFilter = "All";

    // Shared catalogue column system (board profiles + vendor
    // adapters, every vendor incl. ASRock/ASUS): one star text
    // column and one fixed-width badge column, identical for every
    // row. WinUI Grid has no SharedSizeGroup, so a fixed badge
    // column is what keeps the text width and the badge's right
    // edge aligned regardless of badge text length ("VERIFIED"
    // vs "DETECTED ONLY" / "PENDING CAPTURE"). 168 layout units
    // fits the longest known status at 12pt medium plus pill
    // padding; a longer engine status wraps inside the pill
    // instead of clipping or pushing into the text column.
    private const double CatalogueBadgeColumnWidth = 168;
    private const double CatalogueColumnSpacing = 16;
    private const double CatalogueRowMinHeight = 72;
    private bool _diagnosticsRunning;
    private bool _checkAgainBusy;
    private Storyboard? _diagnosticsSpin;
    private bool _releaseArmed;
    private List<(string Title, DiagnosticResult Result)>? _diagnosticSections;

    public CompatibilityPage()
    {
        InitializeComponent();
        Loaded += (_, _) => Refresh();
        AppController.StateChanged += OnStateChanged;
        Unloaded += (_, _) => AppController.StateChanged -= OnStateChanged;
    }

    private void OnStateChanged() => DispatcherQueue.TryEnqueue(Refresh);

    private string? _lastRefreshSignature;

    private void Refresh()
    {
        var s = App.State;
        var detect = s.Detect;
        // Rebuilding every row on each state notification drops
        // keyboard focus (e.g. in the EXPERIMENTAL confirmation)
        // and re-renders the whole catalogue. Skip when the
        // detect report and page UI state are unchanged.
        var signature = string.Join("|",
            detect?.Ok, detect?.BackendUnavailable,
            detect?.ControllerPresent, detect?.SafeMode,
            detect?.MotherboardModel, detect?.ControllerVid,
            detect?.ControllerPid, detect?.RamTotalGb,
            detect is null ? "" : string.Join(",",
                detect.ControllableChannels),
            detect is null ? "" : string.Join(";",
                detect.Headers.Select(h =>
                    $"{h.Key}:{h.Controllable}:{h.ConfiguredLeds}")),
            detect is null ? "" : string.Join(";",
                detect.Devices.Select(d => $"{d.Name}:{d.Present}")),
            detect?.BoardProfiles.Count, detect?.Adapters.Count,
            _catalogueOpen, _checkAgainBusy, _intelCategoryFilter, _intelManufacturerFilter);
        if (signature == _lastRefreshSignature) return;
        _lastRefreshSignature = signature;

        // Safe Mode shows in the global shell banner only.
        RefreshHardware(detect);
        RefreshDeviceIntelligence(detect);
        RefreshCatalogue(detect);
        RefreshCapabilityRegistry();
    }

    // ---------------------------------------------------- detected cells

    private void RefreshHardware(DetectResult? detect)
    {
        if (detect is null)
        {
            SetCell(MotherboardDot, MotherboardTitle, MotherboardDetail,
                MotherboardBadge, MotherboardBadgeText,
                "Motherboard", "Detecting…", controllable: false, badgeLabel: null);
            SetCell(HeadersDot, HeadersTitle, HeadersDetail,
                HeadersBadge, HeadersBadgeText,
                "ARGB Headers", "Detecting…", controllable: false, badgeLabel: null);
            SetCell(RamDot, RamTitle, RamDetail, RamBadge, RamBadgeText,
                "RAM", "Detecting…", controllable: false, badgeLabel: null);
            SetCell(PeripheralsDot, PeripheralsTitle, PeripheralsDetail,
                PeripheralsBadge, PeripheralsBadgeText,
                "Peripherals", "Detecting…", controllable: false, badgeLabel: null);
            HardwareStatus.Visibility = Visibility.Collapsed;
            HardwareEmpty.Visibility = Visibility.Collapsed;
            DetectedList.Visibility = Visibility.Visible;
            return;
        }

        if (detect.BackendUnavailable)
        {
            SetCell(MotherboardDot, MotherboardTitle, MotherboardDetail,
                MotherboardBadge, MotherboardBadgeText,
                "Motherboard", "Not detected", controllable: false, badgeLabel: null);
            SetCell(HeadersDot, HeadersTitle, HeadersDetail,
                HeadersBadge, HeadersBadgeText,
                "ARGB Headers", "Not detected", controllable: false, badgeLabel: null);
            SetCell(RamDot, RamTitle, RamDetail, RamBadge, RamBadgeText,
                "RAM", "Not detected", controllable: false, badgeLabel: null);
            SetCell(PeripheralsDot, PeripheralsTitle, PeripheralsDetail,
                PeripheralsBadge, PeripheralsBadgeText,
                "Peripherals", "Not detected", controllable: false, badgeLabel: null);
            HardwareStatus.Text =
                detect.Error ?? "Neuro Engine unavailable.";
            HardwareStatus.Visibility = Visibility.Visible;
            HardwareEmpty.Visibility = Visibility.Collapsed;
            DetectedList.Visibility = Visibility.Visible;
            return;
        }

        HardwareStatus.Visibility = Visibility.Collapsed;
        var extras = NeuroEngineClient.LastDetectExtras;
        // Empty state only when the engine answered and found
        // nothing at all; detecting/unavailable keep the rows.
        var nothingDetected = !detect.ControllerPresent &&
            string.IsNullOrEmpty(detect.MotherboardModel) &&
            detect.Headers.Count == 0 &&
            !detect.Devices.Any(d => d.Present);
        HardwareEmpty.Visibility = nothingDetected
            ? Visibility.Visible : Visibility.Collapsed;
        DetectedList.Visibility = nothingDetected
            ? Visibility.Collapsed : Visibility.Visible;

        // Motherboard: the model is the title; the detail names the
        // controller and its USB ids when the engine reported them.
        // VERIFIED only when the engine authorised channels on it.
        var motherboardPresent = detect.ControllerPresent ||
            !string.IsNullOrEmpty(detect.MotherboardModel);
        var motherboardControllable = detect.ControllerPresent &&
            detect.ControllableChannels.Count > 0 &&
            SafetyGate.HasVerifiedController(detect);
        var vid = detect.ControllerVid ?? extras.ControllerVid;
        var pid = detect.ControllerPid ?? extras.ControllerPid;
        SetCell(MotherboardDot, MotherboardTitle, MotherboardDetail,
            MotherboardBadge, MotherboardBadgeText,
            motherboardPresent
                ? detect.MotherboardName ?? detect.MotherboardModel ?? "Motherboard"
                : "Motherboard",
            !motherboardPresent
                ? "Not detected"
                : vid is not null && pid is not null
                    ? $"Aura controller {vid.ToUpperInvariant()}:{pid.ToUpperInvariant()}"
                    : "Controller detected",
            motherboardControllable,
            !motherboardPresent
                ? null
                : motherboardControllable ? "VERIFIED" : "DETECTED ONLY");

        // ARGB headers as one cell, not one row per header.
        var controllable = SafetyGate.HasVerifiedController(detect)
            ? detect.Headers.Count(h => h.Controllable)
            : 0;
        SetCell(HeadersDot, HeadersTitle, HeadersDetail,
            HeadersBadge, HeadersBadgeText,
            "ARGB Headers",
            controllable == 0
                ? "Not detected"
                : $"{controllable} header{(controllable == 1 ? "" : "s")} · 5V addressable",
            controllable > 0,
            controllable == 0
                ? null
                : controllable > 0 ? "VERIFIED" : "DETECTED ONLY");

        // RAM is detected only; control stays blocked for safety.
        var ram = PageHelpers.RamDevices();
        var ramTotalGb = detect.RamTotalGb ?? extras.RamTotalGb;
        SetCell(RamDot, RamTitle, RamDetail, RamBadge, RamBadgeText,
            ram.Count > 0 && ramTotalGb is > 0
                ? $"RAM {ramTotalGb:0} GB"
                : "RAM",
            ram.Count == 0 ? "Not detected" : PageHelpers.RamPairText(ram),
            controllable: false,
            ram.Count == 0 ? null : "DETECTED ONLY");

        // Peripherals: present devices that are not the motherboard,
        // RAM or a GPU. Detection is not control, so the badge never
        // claims more than DETECTED ONLY here.
        var peripherals = PageHelpers.PeripheralDevices()
            .Select(d => d.Name)
            .Distinct()
            .ToList();
        SetCell(PeripheralsDot, PeripheralsTitle, PeripheralsDetail,
            PeripheralsBadge, PeripheralsBadgeText,
            "Peripherals",
            peripherals.Count == 0
                ? "Not detected"
                : string.Join(" · ", peripherals),
            controllable: false,
            peripherals.Count == 0 ? null : "DETECTED ONLY");
    }

    /// <summary>
    /// One detected cell. The dot is green only when the hardware is
    /// actually controllable; detected-only hardware stays muted.
    /// </summary>
    private static void SetCell(Ellipse dot, TextBlock title, TextBlock detail,
        Border badge, TextBlock badgeText,
        string titleText, string detailText, bool controllable, string? badgeLabel)
    {
        dot.Fill = Brush(controllable ? "SuccessBrush" : "MutedBrush");
        title.Text = titleText;
        detail.Text = detailText;
        if (badgeLabel is null)
        {
            badge.Visibility = Visibility.Collapsed;
            return;
        }
        badge.Visibility = Visibility.Visible;
        badgeText.Text = badgeLabel;
        ApplyBadgeColours(badge, badgeText, badgeLabel);
    }

    /// <summary>
    /// Badge pill: 10% background, 40-50% border, full-strength text.
    /// EXPERIMENTAL is amber (#FBBF24 border/background, #FCD34D
    /// text) from local brushes, never the grey of a disabled row.
    /// </summary>
    private static void ApplyBadgeColours(Border badge, TextBlock text, string state)
    {
        var (border, background, foreground) = state switch
        {
            "VERIFIED" => (
                Color.FromArgb(102, 34, 197, 94),
                Color.FromArgb(26, 34, 197, 94),
                Color.FromArgb(255, 34, 197, 94)),
            "EXPERIMENTAL" => (
                Color.FromArgb(128, 251, 191, 36),
                Color.FromArgb(26, 251, 191, 36),
                Color.FromArgb(255, 252, 211, 77)),
            // PENDING CAPTURE / DETECTED ONLY / BLOCKED: grey,
            // muted alpha bg 10% + border 40%, full muted text.
            _ => (
                Color.FromArgb(102, 138, 144, 181),
                Color.FromArgb(26, 138, 144, 181),
                Color.FromArgb(255, 138, 144, 181))
        };
        badge.Background = new SolidColorBrush(background);
        badge.BorderBrush = new SolidColorBrush(border);
        text.Foreground = new SolidColorBrush(foreground);
    }

    private static Border StatePill(string state, bool success = false)
    {
        var text = new TextBlock
        {
            Text = string.IsNullOrEmpty(state) ? "UNKNOWN" : state,
            FontSize = 12,
            LineHeight = 16,
            FontWeight = FontWeights.Medium,
            TextAlignment = TextAlignment.Center,
            HorizontalAlignment = HorizontalAlignment.Center,
            VerticalAlignment = VerticalAlignment.Center
        };
        var pill = new Border
        {
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(8),
            Padding = new Thickness(12, 4, 12, 4),
            MinHeight = 26,
            HorizontalAlignment = HorizontalAlignment.Right,
            VerticalAlignment = VerticalAlignment.Center,
            Child = text
        };
        ApplyBadgeColours(pill, text, success ? "VERIFIED" : state);
        return pill;
    }

    // ---------------------------------------------------------- drivers

    private static int StateOrder(string state) => state switch
    {
        "VERIFIED" => 0,
        "EXPERIMENTAL" => 1,
        "PENDING CAPTURE" => 2,
        "BLOCKED" => 3,
        _ => 4
    };

    // -------------------------------------------------------- catalogue

    private void CatalogueToggle_Click(object sender, RoutedEventArgs e)
    {
        _catalogueOpen = !_catalogueOpen;
        RefreshCatalogue(App.State.Detect);
    }

    private void RefreshCatalogue(DetectResult? detect)
    {
        var extras = NeuroEngineClient.LastDetectExtras;
        var profiles = detect is { BoardProfiles.Count: > 0 }
            ? detect.BoardProfiles
            : extras.BoardProfiles;
        var adapters = detect is { Adapters.Count: > 0 }
            ? detect.Adapters
            : extras.Adapters;
        var count = profiles.Count + adapters.Count;

        CatalogueCountText.Text = count.ToString();
        Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(
            CatalogueToggle,
            $"{(_catalogueOpen ? "Collapse" : "Expand")} device " +
            $"catalogue, {count} {(count == 1 ? "entry" : "entries")}");
        PageHelpers.Animate(CatalogueChevronRotate, "Angle",
            _catalogueOpen ? 180 : 0, 200);
        CataloguePanel.Visibility = _catalogueOpen
            ? Visibility.Visible : Visibility.Collapsed;
        if (_catalogueOpen && !_cataloguePanelShown)
        {
            // Fade in on open only (not on every refresh, so focus
            // and reading position are undisturbed). Height is not
            // animated: with many entries that would thrash layout.
            // PageHelpers.Animate settles instantly under reduced
            // motion. Closing collapses immediately so hidden rows
            // never stay focusable during a fade-out.
            CataloguePanel.Opacity = 0;
            PageHelpers.Animate(CataloguePanel, "Opacity", 1, 200);
        }
        _cataloguePanelShown = _catalogueOpen;
        CataloguePanel.Children.Clear();
        if (!_catalogueOpen) return;

        if (count == 0)
        {
            // Honest empty state: the catalogue is whatever the
            // engine reported, and it reported nothing.
            CataloguePanel.Children.Add(Muted(
                "The Neuro Engine did not report any board profiles or " +
                "vendor adapters."));
            return;
        }

        if (profiles.Count > 0)
        {
            var section = new StackPanel { Spacing = 4 };
            section.Children.Add(CatalogueSectionHeading("Board profiles"));
            section.Children.Add(new TextBlock
            {
                FontSize = 14,
                LineHeight = 21,
                Foreground = Brush("MutedBrush"),
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 0, 0, 12),
                Text = "Profiles come from published specifications. " +
                       "COMPATIBLE is not VERIFIED: no command is sent to " +
                       "these boards until the exact controller is " +
                       "physically verified."
            });
            for (var i = 0; i < profiles.Count; i++)
                section.Children.Add(BoardProfileRow(
                    profiles[i], last: i == profiles.Count - 1));
            CataloguePanel.Children.Add(section);
        }

        if (adapters.Count > 0)
        {
            var section = new StackPanel { Spacing = 4 };
            section.Children.Add(CatalogueSectionHeading("Vendor adapters"));
            for (var i = 0; i < adapters.Count; i++)
                section.Children.Add(AdapterRow(
                    adapters[i], last: i == adapters.Count - 1));
            CataloguePanel.Children.Add(section);
        }
    }

    private static TextBlock CatalogueSectionHeading(string text) => new()
    {
        Text = text,
        FontSize = 17,
        FontWeight = FontWeights.Bold,
        Foreground = Brush("TextBrush"),
        TextWrapping = TextWrapping.Wrap,
        Margin = new Thickness(0, 0, 0, 4)
    };

    // One title/detail style for every catalogue row, so hierarchy
    // and line rhythm cannot drift per vendor: manufacturer/model
    // title, controller/protocol/note muted underneath. Both wrap
    // (never trim) so long names stay fully readable in the star
    // column at narrow widths.
    private static TextBlock CatalogueTitle(string text) => new()
    {
        Text = text,
        FontSize = 16,
        FontWeight = FontWeights.Medium,
        LineHeight = 21,
        Foreground = Brush("TextBrush"),
        TextWrapping = TextWrapping.Wrap
    };

    private static TextBlock CatalogueDetail(string text) => new()
    {
        Text = text,
        FontSize = 13,
        LineHeight = 20,
        Foreground = Brush("MutedBrush"),
        TextWrapping = TextWrapping.Wrap
    };

    private Border BoardProfileRow(BoardProfileInfo profile, bool last)
    {
        var stack = new StackPanel
        {
            Spacing = 2,
            VerticalAlignment = VerticalAlignment.Top
        };
        // Some models already carry the manufacturer ("ASRock
        // Deskmini ..."); do not print it twice and push the row
        // wider than every other vendor's.
        var manufacturer = (profile.Manufacturer ?? "").Trim();
        var model = (profile.Model ?? "").Trim();
        var title = model.Length == 0 ? manufacturer
            : manufacturer.Length == 0 ||
              model.StartsWith(manufacturer + " ",
                  StringComparison.OrdinalIgnoreCase)
                ? model
                : $"{manufacturer} {model}";
        stack.Children.Add(CatalogueTitle(title));
        stack.Children.Add(CatalogueDetail(
            $"{profile.ControllerType} · " +
            $"{profile.ArgbHeaders?.ToString() ?? "—"}x ARGB 5V · " +
            $"{profile.Rgb12vHeaders?.ToString() ?? "—"}x RGB 12V · " +
            "onboard zones " +
            (profile.OnboardZones is >= 0
                ? profile.OnboardZones.Value.ToString()
                : "NOT VERIFIED")));
        if (!string.IsNullOrWhiteSpace(profile.Protocol))
            stack.Children.Add(CatalogueDetail(profile.Protocol));
        if (!string.IsNullOrWhiteSpace(profile.Note))
            stack.Children.Add(CatalogueDetail(profile.Note));
        // Green only for a physically verified profile; a
        // catalogue label alone never earns VERIFIED colours.
        // ASRock (and every unverified board) stays DETECTED ONLY /
        // NOT VERIFIED with no Apply or command path from here:
        // catalogue rows are not interactive and never look so.
        return CatalogueRow(stack,
            StatePill(profile.Status,
                success: profile.PhysicalTestVerified &&
                    string.Equals(profile.Status, "VERIFIED",
                        StringComparison.OrdinalIgnoreCase)),
            last);
    }

    private Border AdapterRow(AdapterInfo adapter, bool last)
    {
        var stack = new StackPanel
        {
            Spacing = 2,
            VerticalAlignment = VerticalAlignment.Top
        };
        stack.Children.Add(CatalogueTitle(
            string.IsNullOrWhiteSpace(adapter.Ecosystem)
                ? adapter.Vendor
                : $"{adapter.Vendor} · {adapter.Ecosystem}"));
        if (!string.IsNullOrWhiteSpace(adapter.Note))
            stack.Children.Add(CatalogueDetail(adapter.Note));
        // Controllable flag alone never earns VERIFIED colours.
        return CatalogueRow(stack,
            StatePill(adapter.Status,
                success: string.Equals(adapter.Status, "VERIFIED",
                    StringComparison.OrdinalIgnoreCase)),
            last);
    }

    /// <summary>
    /// The one catalogue row layout for board profiles and vendor
    /// adapters alike. Text takes the star column (MinWidth 0, so
    /// it wraps instead of forcing the row wider than the window);
    /// the badge sits right-aligned in the shared fixed-width
    /// column, top-aligned with the title's first line. Top (not
    /// centre) alignment is deliberate: rows vary from one detail
    /// line to several wrapped lines, and a centred pill would
    /// float at a different height on every row, while a
    /// top-aligned pill always lines up with its title. Rows are
    /// display-only, so no hover/selected/focus state is faked.
    /// All sizes are layout units, so DPI scaling is automatic.
    /// </summary>
    private static Border CatalogueRow(StackPanel stack, Border pill, bool last)
    {
        var grid = new Grid { ColumnSpacing = CatalogueColumnSpacing };
        grid.ColumnDefinitions.Add(new ColumnDefinition
        {
            Width = new GridLength(1, GridUnitType.Star),
            MinWidth = 0
        });
        grid.ColumnDefinitions.Add(new ColumnDefinition
        {
            Width = new GridLength(CatalogueBadgeColumnWidth),
            MinWidth = CatalogueBadgeColumnWidth,
            MaxWidth = CatalogueBadgeColumnWidth
        });
        Grid.SetColumn(stack, 0);
        grid.Children.Add(stack);

        pill.HorizontalAlignment = HorizontalAlignment.Right;
        pill.VerticalAlignment = VerticalAlignment.Top;
        pill.Margin = new Thickness(0, -2, 0, 0);
        pill.MaxWidth = CatalogueBadgeColumnWidth;
        if (pill.Child is TextBlock pillText)
        {
            // A status longer than the column wraps inside the
            // pill (growing its height) rather than clipping.
            pillText.TextWrapping = TextWrapping.Wrap;
            pillText.TextAlignment = TextAlignment.Center;
        }
        Grid.SetColumn(pill, 1);
        grid.Children.Add(pill);

        return new Border
        {
            BorderBrush = Brush("BorderBrush"),
            BorderThickness = new Thickness(0, 0, 0, last ? 0 : 1),
            Padding = new Thickness(0, 16, 0, 16),
            MinHeight = CatalogueRowMinHeight,
            Child = grid
        };
    }

    // ------------------------------------------------------- diagnostics

    /// <summary>Explicit re-detect (Check Again): fresh engine
    /// detect, selection/confirmed state preserved by the shared
    /// route, nothing re-applied automatically.</summary>
    private async void CheckAgain_Click(object sender, RoutedEventArgs e)
    {
        if (_checkAgainBusy || _diagnosticsRunning) return;
        _checkAgainBusy = true;
        CheckAgainButton.IsEnabled = false;
        CheckAgainText.Text = "Checking…";
        try
        {
            await PageHelpers.RedetectPreservingAsync();
            var detect = App.State.Detect;
            ReleaseMessage.Text = detect switch
            {
                null => "Check again: no result was reported by the Neuro Engine.",
                { BackendUnavailable: true } =>
                    $"Check again: not connected. {detect.Error ?? detect.StatusMessage ?? "Neuro Engine unavailable."}",
                { SafeMode: true } =>
                    "Check again: safe mode is still on; lighting " +
                    "commands stay paused and nothing was sent.",
                _ => detect.ControllerPresent
                    ? $"Check again: controller detected, {detect.ControllableChannels.Count} controllable channel(s). Nothing was re-applied automatically."
                    : "Check again: connected, but no supported controller was found."
            };
            ReleaseMessage.Visibility = Visibility.Visible;
        }
        catch (Exception ex)
        {
            ReleaseMessage.Text = $"Check again failed: {ex.Message}";
            ReleaseMessage.Visibility = Visibility.Visible;
        }
        finally
        {
            _checkAgainBusy = false;
            CheckAgainButton.IsEnabled = true;
            CheckAgainText.Text = "Check again";
            Refresh();
        }
    }

    private async void RunDiagnostics_Click(object sender, RoutedEventArgs e)
    {
        if (_diagnosticsRunning) return;
        var client = NeuroEngineClient.Current;
        _diagnosticsRunning = true;
        RunDiagnosticsButton.IsEnabled = false;
        StartDiagnosticsSpin();
        RunDiagnosticsText.Text = "Checking…";
        try
        {
            if (client is null || !client.IsRunning)
            {
                // No live engine channel: say so, never invent rows.
                var unavailable = new DiagnosticResult
                {
                    Ok = false,
                    Error = "Neuro Engine is unavailable, so diagnostics " +
                            "cannot run.",
                    BackendUnavailable = true
                };
                _diagnosticSections = new()
                {
                    ("Engine status", unavailable),
                    ("Conflicts", unavailable),
                    ("Capabilities", unavailable)
                };
            }
            else
            {
                var status = await client.DiagnosticAsync(
                    "getStatus", "Could not read Neuro Engine status");
                var conflicts = await client.DiagnosticAsync(
                    "getConflicts", "Could not read conflict state");
                var capabilities = await client.DiagnosticAsync(
                    "getCapabilities", "Could not read capabilities");
                _diagnosticSections = new()
                {
                    ("Engine status", status),
                    ("Conflicts", conflicts),
                    ("Capabilities", capabilities)
                };
            }
        }
        finally
        {
            _diagnosticsRunning = false;
            StopDiagnosticsSpin();
            RunDiagnosticsButton.IsEnabled = true;
            RunDiagnosticsText.Text = "Run diagnostics";
            RenderDiagnostics();
        }
    }

    private async void ReleaseOwnership_Click(object sender, RoutedEventArgs e)
    {
        if (!_releaseArmed)
        {
            // Two-click confirm: the first click only explains.
            _releaseArmed = true;
            ReleaseOwnershipText.Text = "Confirm release";
            ReleaseMessage.Text =
                "Release lighting ownership? The Neuro Engine forgets its " +
                "channel selection. No lighting command is sent. " +
                "Click again to confirm.";
            ReleaseMessage.Visibility = Visibility.Visible;
            return;
        }
        _releaseArmed = false;
        ReleaseOwnershipText.Text = "Release ownership";
        var client = NeuroEngineClient.Current;
        if (client is null || !client.IsRunning)
        {
            ReleaseMessage.Text =
                "Neuro Engine is unavailable, so ownership cannot be released.";
            ReleaseMessage.Visibility = Visibility.Visible;
            return;
        }
        var result = await client.DiagnosticAsync(
            "releaseOwnership", "Could not release lighting ownership");
        ReleaseMessage.Text = result.Ok
            ? "Ownership released. Re-detect or apply again to take control back."
            : result.Error ?? "Could not release ownership.";
        ReleaseMessage.Visibility = Visibility.Visible;
    }

    // Refresh icon spins while diagnostics run (1s linear),
    // reduced-motion aware; stops on completion.
    private void StartDiagnosticsSpin()
    {
        try
        {
            if (!new Windows.UI.ViewManagement.UISettings()
                    .AnimationsEnabled)
                return;
        }
        catch { /* default to enabled */ }
        var anim = new DoubleAnimation
        {
            From = 0,
            To = 360,
            Duration = new Duration(TimeSpan.FromSeconds(1)),
            RepeatBehavior = RepeatBehavior.Forever
        };
        Storyboard.SetTarget(anim, DiagnosticsIconRotate);
        Storyboard.SetTargetProperty(anim, "Angle");
        _diagnosticsSpin = new Storyboard();
        _diagnosticsSpin.Children.Add(anim);
        _diagnosticsSpin.Begin();
    }

    private void StopDiagnosticsSpin()
    {
        _diagnosticsSpin?.Stop();
        _diagnosticsSpin = null;
        DiagnosticsIconRotate.Angle = 0;
    }

    private void RenderDiagnostics()
    {
        DiagnosticsPanel.Children.Clear();
        DiagnosticsExplainer.Visibility = _diagnosticSections is null
            ? Visibility.Visible : Visibility.Collapsed;
        if (_diagnosticSections is null) return;

        foreach (var (title, result) in _diagnosticSections)
        {
            var section = new StackPanel { Spacing = 8 };
            section.Children.Add(new TextBlock
            {
                Text = title.ToUpperInvariant(),
                FontSize = 14,
                FontWeight = FontWeights.Medium,
                CharacterSpacing = 140,
                Foreground = Brush("MutedBrush")
            });
            if (result.Ok && result.Rows.Count > 0)
            {
                var grid = new Grid { ColumnSpacing = 24, RowSpacing = 8 };
                grid.ColumnDefinitions.Add(new ColumnDefinition
                    { Width = new GridLength(1, GridUnitType.Star) });
                grid.ColumnDefinitions.Add(new ColumnDefinition
                    { Width = new GridLength(2, GridUnitType.Star) });
                for (var i = 0; i < result.Rows.Count; i++)
                {
                    grid.RowDefinitions.Add(new RowDefinition
                        { Height = GridLength.Auto });
                    var label = new TextBlock
                    {
                        Text = result.Rows[i].Label,
                        Style = (Style)Application.Current.Resources["MonoText"],
                        FontSize = 13,
                        VerticalAlignment = VerticalAlignment.Top,
                        TextTrimming = TextTrimming.CharacterEllipsis
                    };
                    ToolTipService.SetToolTip(label, result.Rows[i].Label);
                    Grid.SetRow(label, i);
                    Grid.SetColumn(label, 0);
                    grid.Children.Add(label);
                    var value = new TextBlock
                    {
                        Text = result.Rows[i].Value,
                        Style = (Style)Application.Current.Resources["MonoText"],
                        FontSize = 13,
                        Foreground = Brush("TextBrush"),
                        VerticalAlignment = VerticalAlignment.Top,
                        TextWrapping = TextWrapping.Wrap
                    };
                    Grid.SetRow(value, i);
                    Grid.SetColumn(value, 1);
                    grid.Children.Add(value);
                }
                section.Children.Add(grid);
            }
            else
            {
                section.Children.Add(Muted(result.Ok
                    ? "The Neuro Engine answered without reporting any fields."
                    : result.Error ?? "No answer from the Neuro Engine."));
            }
            DiagnosticsPanel.Children.Add(section);
        }
    }


    private void IntelCategoryFilter_Click(object sender, RoutedEventArgs e)
    {
        if (sender is not Button { Tag: string tag }) return;
        _intelCategoryFilter = Enum.TryParse<DeviceCategory>(tag, out var parsed)
            ? parsed
            : null;
        Refresh();
    }

    private void IntelBrandFilter_Click(object sender, RoutedEventArgs e)
    {
        if (sender is not Button { Tag: string tag }) return;
        _intelManufacturerFilter = string.IsNullOrWhiteSpace(tag) ? "All" : tag;
        Refresh();
    }

    private void RefreshDeviceIntelligence(DetectResult? detect)
    {
        IntelligencePanel.Children.Clear();
        if (detect is null)
        {
            IntelligenceSummary.Text = "Discovering hardware capability records…";
            return;
        }
        var all = DeviceIntelligenceService.Discover(detect);
        var filtered = DeviceIntelligenceService.Filter(
            all, _intelCategoryFilter, _intelManufacturerFilter);
        var verifiedCount = all.Count(r => r.Status == CapabilityStatus.Verified);
        IntelligenceSummary.Text =
            $"{all.Count} device record(s) discovered ({verifiedCount} VERIFIED, " +
            $"{all.Count - verifiedCount} non-verified / zero-write). Showing {filtered.Count}.";

        if (filtered.Count == 0)
        {
            IntelligencePanel.Children.Add(Muted(
                "No discovered devices match the active category/brand filter."));
            return;
        }

        for (var i = 0; i < filtered.Count; i++)
        {
            var rec = filtered[i];
            var row = new Grid { ColumnSpacing = 16, Padding = new Thickness(0, 12, 0, 12) };
            row.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(1, GridUnitType.Star) });
            row.ColumnDefinitions.Add(new ColumnDefinition
                { Width = new GridLength(CatalogueBadgeColumnWidth) });

            var textStack = new StackPanel { Spacing = 2, VerticalAlignment = VerticalAlignment.Center };
            textStack.Children.Add(new TextBlock
            {
                Text = $"{rec.Manufacturer} · {rec.Model}",
                FontSize = 15,
                FontWeight = FontWeights.Medium,
                Foreground = Brush("TextBrush"),
                TextWrapping = TextWrapping.Wrap
            });
            var vidPid = rec.Vid is not null && rec.Pid is not null
                ? $" · {rec.Vid.ToUpperInvariant()}:{rec.Pid.ToUpperInvariant()}"
                : "";
            var zones = rec.SupportedZones.Count > 0
                ? $" · Zones: {string.Join(", ", rec.SupportedZones.Select(PageHelpers.ZoneDisplayName))}"
                : "";
            textStack.Children.Add(new TextBlock
            {
                Text = $"{rec.Category} · {rec.InterfaceType}{vidPid} · Confidence {rec.ConfidenceScore:P0}{zones}",
                FontSize = 13,
                Foreground = Brush("MutedBrush"),
                TextWrapping = TextWrapping.Wrap
            });
            textStack.Children.Add(new TextBlock
            {
                Text = rec.ControlExplanation,
                FontSize = 12,
                Foreground = Brush("MutedBrush"),
                TextWrapping = TextWrapping.Wrap
            });
            Grid.SetColumn(textStack, 0);
            row.Children.Add(textStack);

            var pill = StatePill(rec.StatusBadge, success: rec.Status == CapabilityStatus.Verified);
            Grid.SetColumn(pill, 1);
            row.Children.Add(pill);

            IntelligencePanel.Children.Add(new Border
            {
                BorderBrush = Brush("BorderBrush"),
                BorderThickness = new Thickness(0, 0, 0, i == filtered.Count - 1 ? 0 : 1),
                Child = row
            });
        }
    }

    private static TextBlock Muted(string text) => new()
    {
        Text = text,
        FontSize = 13,
        Foreground = Brush("MutedBrush"),
        TextWrapping = TextWrapping.Wrap
    };

    private static Brush Brush(string key) =>
        (Brush)Application.Current.Resources[key];

    private void RefreshCapabilityRegistry()
    {
        var (json, backend) = RustCoreBridge.GetHardwareCapabilityRegistryJsonWithFallback();
        var status = json.Contains("PENDING CAPTURE") ? "PENDING CAPTURE" : "NOT VERIFIED";
        CapabilityRegistrySummary.Text =
            $"Primary Target: ASUS TUF GAMING B850M-E WIFI · Controller: UNVERIFIED / NOT CAPTURED · Status: {status} · " +
            $"Supported: Discover, Inspect, Preview · Unsupported: SetColor, SetBrightness, SetEffect · " +
            $"Limitations: Zero-write enforced until independent protocol & physical verification · Source: {backend} · Inspected: {DateTimeOffset.UtcNow:u}";
    }
}
