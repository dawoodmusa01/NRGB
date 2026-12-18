using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using NrgbWinUI.Models;
using NrgbWinUI.Pages;
using NrgbWinUI.Services;

namespace NrgbWinUI.Controls;

/// <summary>Sync Center on Home (Dawood, 2026-12-17): Select
/// all supported plus the synced/selected/confirmed status,
/// in the existing Home design. There is no separate Sync
/// Center page or sidebar item any more, and no Master effect
/// box (removed 2026-12-17 13:29): speed and brightness live
/// in Quick lighting, device/zone selection is the Home
/// device cards + Device Zones, and profiles are the profile
/// bar at the top of Home. RAM / pending-capture devices are
/// never written.</summary>
public sealed partial class SyncCenterControl : UserControl
{
    private bool _subscribed;
    private bool _selectAllBusy;

    public SyncCenterControl()
    {
        InitializeComponent();
        Loaded += (_, _) =>
        {
            if (!_subscribed)
            {
                AppController.StateChanged += OnStateChanged;
                _subscribed = true;
            }
            Refresh();
        };
        Unloaded += (_, _) =>
        {
            if (_subscribed)
            {
                AppController.StateChanged -= OnStateChanged;
                _subscribed = false;
            }
        };
    }

    private void OnStateChanged() =>
        DispatcherQueue.TryEnqueue(Refresh);

    private void Refresh()
    {
        var s = App.State;
        var detect = s.Detect;
        var argbChannels = PageHelpers.ArgbChannels();
        var peripheralsControllable =
            detect?.ControllableChannels.Contains("peripherals") == true;
        var supportedChannels = argbChannels
            .Concat(peripheralsControllable
                ? new[] { "peripherals" } : Array.Empty<string>())
            .Distinct().ToList();
        var canSelectAll = supportedChannels.Count > 0 &&
            supportedChannels.Any(c => !s.Selected.Contains(c));
        SelectAllButton.IsEnabled = canSelectAll && !_selectAllBusy;
        var selectAllTip = supportedChannels.Count == 0
            ? "No supported devices detected"
            : !canSelectAll
                ? "All supported devices are already selected"
                : "Select all supported devices";
        Microsoft.UI.Xaml.Automation.AutomationProperties.SetHelpText(
            SelectAllButton, selectAllTip);
        ToolTipService.SetToolTip(SelectAllButton, selectAllTip);
        ToolTipService.SetToolTip(SelectAllHost, selectAllTip);

        var controllable = (detect?.ControllableChannels ??
            new List<string>()).Distinct().ToList();
        var synced = PageHelpers.SyncedCount(controllable);
        SyncStatus.Text =
            $"{synced} of {controllable.Count} synced \u00b7 " +
            $"{s.Selected.Count} selected \u00b7 " +
            $"{s.Applied.Count} confirmed lit";
    }

    private async void SelectAll_Click(object sender, RoutedEventArgs e)
    {
        if (_selectAllBusy) return;
        var channels = PageHelpers.ArgbChannels().Distinct().ToList();
        if (App.State.Detect?.ControllableChannels
                .Contains("peripherals") == true)
            channels = channels.Append("peripherals")
                .Distinct().ToList();
        if (channels.Count == 0)
        {
            SyncMessage.Text =
                "No supported devices are available to select.";
            SyncMessage.Visibility = Visibility.Visible;
            return;
        }
        _selectAllBusy = true;
        Refresh();
        try { await PageHelpers.QueueSelectAsync(channels.ToArray()); }
        finally
        {
            _selectAllBusy = false;
            Refresh();
        }
    }
}
