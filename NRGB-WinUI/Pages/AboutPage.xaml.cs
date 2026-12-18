using System.Net;
using System.Net.Http;
using System.Text.Json;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using NrgbWinUI.Services;
using Windows.UI.ViewManagement;

namespace NrgbWinUI.Pages;

/// <summary>
/// Support, controller, help and licence (Electron
/// AboutPanel rows). Controller reads the real detect result -
/// firmware is shown only when the engine reports it, otherwise
/// Detected / Not detected. Update checking is a real GitHub
/// releases lookup; every outcome is reported as-is.
/// </summary>
public sealed partial class AboutPage : Page
{
    private static readonly HttpClient Http = CreateHttpClient();
    private bool _checking;
    private Storyboard? _messageFade;

    public AboutPage()
    {
        InitializeComponent();
        var version = MainWindow.AppVersionText();
        VersionTitleText.Text = $"Version {version}";
        VersionBadgeText.Text = version;
        VersionRowText.Text = version;
        Loaded += (_, _) => RefreshController();
        AppController.StateChanged += OnStateChanged;
        Unloaded += (_, _) =>
        {
            _messageFade?.Stop();
            _messageFade = null;
            UpdateMessage.Opacity = 1;
            AppController.StateChanged -= OnStateChanged;
        };
    }

    private void OnStateChanged() =>
        DispatcherQueue.TryEnqueue(RefreshController);

    private void RefreshController()
    {
        var detect = App.State.Detect;
        // Firmware only when the engine reported a real value;
        // empty/whitespace is "Detected", never a blank or an
        // invented version.
        var text = detect is { ControllerPresent: true }
            ? string.IsNullOrWhiteSpace(detect.Firmware)
                ? "Detected"
                : detect.Firmware.Trim()
            : "Not detected";
        if (ControllerText.Text != text) ControllerText.Text = text;

        // Cross-brand sync & zone plan lives here now (moved
        // from Sync Center, Dawood 2026-12-16). Same honest
        // plan: participating vs excluded zero-write devices.
        var s = App.State;
        var records = DeviceIntelligenceService.Discover(detect);
        var syncPlan = CrossBrandSyncEngine.PlanSync(
            "Master", records, s.Effect.ToString(), detect);
        var conflictNote = ConflictGuard.DetectSoftwareConflict(detect);
        var participating = syncPlan.ParticipatingDevices.Count == 0
            ? "none"
            : string.Join(", ", syncPlan.ParticipatingDevices
                .Select(p => $"{p.Manufacturer} {p.Model}"));
        var excluded = syncPlan.ExcludedDevices.Count == 0
            ? "none"
            : string.Join("; ", syncPlan.ExcludedDevices
                .Select(e => $"{e.Device.Model} ({e.Reason})"));
        CrossBrandSyncSummary.Text =
            (conflictNote is not null ? conflictNote + " " : "") +
            $"Participating: {participating}. " +
            $"Excluded (zero-write): {excluded}.";
        ZoneSyncSummary.Text =
            $"Direction: {s.Direction} \u00b7 " +
            $"Zone overrides: {s.ZoneConfigs.Count} \u00b7 " +
            "All other zones follow Master unless overridden.";
    }

    private static HttpClient CreateHttpClient()
    {
        var client = new HttpClient { Timeout = TimeSpan.FromSeconds(10) };
        client.DefaultRequestHeaders.UserAgent.ParseAdd("N-RGB");
        client.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github+json");
        return client;
    }

    private async void CheckUpdates_Click(object sender, RoutedEventArgs e)
    {
        if (_checking) return;
        _checking = true;
        CheckUpdatesButton.IsEnabled = false;
        CheckUpdatesButton.Content = "Checking…";
        UpdateMessage.Visibility = Visibility.Collapsed;
        try
        {
            using var response = await Http.GetAsync(
                "https://api.github.com/repos/dawoodmusa01/NRGB/releases/latest");

            if (response.StatusCode == HttpStatusCode.NotFound)
            {
                ShowUpdateMessage(
                    "No published release was found on GitHub yet.");
                return;
            }
            if (!response.IsSuccessStatusCode)
            {
                ShowUpdateMessage(
                    $"Could not check for updates: GitHub returned " +
                    $"{(int)response.StatusCode} {response.ReasonPhrase}.");
                return;
            }

            // Bounded read: a release payload is small; anything
            // larger is refused instead of loaded whole. This
            // check runs only on click and downloads/installs
            // nothing.
            await using var stream =
                await response.Content.ReadAsStreamAsync();
            var buffer = new byte[256 * 1024];
            var total = 0;
            int read;
            while ((read = await stream.ReadAsync(
                       buffer.AsMemory(total, buffer.Length - total))) > 0)
            {
                total += read;
                if (total >= buffer.Length)
                {
                    ShowUpdateMessage(
                        "Could not check for updates: the release " +
                        "response was unexpectedly large.");
                    return;
                }
            }
            using var document = JsonDocument.Parse(
                buffer.AsMemory(0, total));
            var tag = document.RootElement.TryGetProperty("tag_name", out var tagElement)
                ? tagElement.GetString()
                : null;
            if (string.IsNullOrWhiteSpace(tag))
            {
                ShowUpdateMessage(
                    "Could not check for updates: the latest release has no tag.");
                return;
            }

            // Compare against the real assembly version. Compare
            // only when the tag parses as a version; otherwise
            // report both numbers without claiming either is newer.
            var latest = tag.Trim();
            if (latest.Length > 64 || latest.Any(char.IsControl))
            {
                ShowUpdateMessage(
                    "Could not check for updates: the latest " +
                    "release tag was not recognised.");
                return;
            }
            var parsed = Version.TryParse(
                latest.TrimStart('v', 'V'), out var latestVersion)
                ? latestVersion : null;
            var current = System.Reflection.Assembly
                .GetExecutingAssembly().GetName().Version
                ?? new Version(2, 5, 0, 0);
            var mine = MainWindow.AppVersionText();
            ShowUpdateMessage(parsed is null
                ? $"You are on v{mine}. Latest published release on " +
                  $"GitHub: {latest}."
                : parsed > current
                    ? $"Version {latest} is available. You are on v{mine}. Nothing was downloaded or installed."
                    : parsed == current
                        ? $"You are on the latest version (v{mine})."
                        : $"You are on v{mine}. Latest published release " +
                          $"on GitHub: {latest}.");
        }
        catch (Exception ex)
        {
            ShowUpdateMessage($"Could not check for updates: {ex.Message}");
        }
        finally
        {
            _checking = false;
            CheckUpdatesButton.IsEnabled = true;
            CheckUpdatesButton.Content = "Check for updates";
        }
    }

    private void ShowUpdateMessage(string message)
    {
        UpdateMessage.Text = message;
        UpdateMessage.Visibility = Visibility.Visible;
        // 180ms ease-out status fade; reduced motion (or an
        // interrupted fade) always settles at full opacity. The
        // text itself is the confirmed outcome, never animated
        // into existence before the check finishes.
        _messageFade?.Stop();
        _messageFade = null;
        try
        {
            if (!new UISettings().AnimationsEnabled)
            {
                UpdateMessage.Opacity = 1;
                return;
            }
        }
        catch { /* default to enabled */ }
        var fade = new DoubleAnimationUsingKeyFrames();
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero), Value = 0.35
        });
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(
                TimeSpan.FromMilliseconds(180)),
            Value = 1,
            KeySpline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.01, 0), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) }
        });
        Storyboard.SetTarget(fade, UpdateMessage);
        Storyboard.SetTargetProperty(fade, "Opacity");
        var storyboard = new Storyboard();
        storyboard.Children.Add(fade);
        storyboard.Completed += (_, _) =>
        {
            if (!ReferenceEquals(_messageFade, storyboard)) return;
            _messageFade = null;
            UpdateMessage.Opacity = 1;
        };
        _messageFade = storyboard;
        storyboard.Begin();
    }

}
