using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using NrgbWinUI.Models;
using NrgbWinUI.Pages;
using NrgbWinUI.Services;
using Windows.UI;
using Windows.UI.ViewManagement;

namespace NrgbWinUI.Controls;

/// <summary>The one profile bar on Home (Dawood, 2026-12-17):
/// select (loads the profile) / save / export / import square
/// buttons in a round-edge bar, with the single ON/OFF power
/// button at the right end. Profiles used to live in two
/// duplicate places (Sync Center and Settings); both are gone,
/// this bar is the only profile surface. Load puts the saved
/// look into the preview draft (nothing is sent; Apply to
/// device sends it), except an engine-only profile with no
/// local look, which goes through the shared engine profile
/// apply route. Export/import are JSON files through the
/// system pickers; a bad or gradient profile file is refused
/// with a clear error and nothing is applied.</summary>
public sealed partial class ProfileBarControl : UserControl
{
    // Shown inside the dropdown when nothing is saved yet, so
    // clicking Profile never opens an empty grey slab
    // (Dawood, 2026-12-17). It is not a real profile: TypedName
    // treats it as empty and picking it clears the box.
    private const string EmptyProfileItem = "No saved profiles yet";
    private const string SelectPlaceholder = "Select a profile";
    private List<string> _profiles = new();
    private List<string> _engineProfiles = new();
    private Dictionary<string, LightingProfileDocument> _localDocs =
        new(StringComparer.OrdinalIgnoreCase);
    private string? _selectedProfile;
    private bool _busy;
    private bool _subscribed;
    private bool _fieldHovered;
    private bool _fieldFocused;
    private bool _dropDownOpen;
    private int _loadGeneration;
    private static readonly SolidColorBrush SelectTextNormal =
        new(Color.FromArgb(255, 244, 245, 255)); // #F4F5FF
    private static readonly SolidColorBrush SelectTextPlaceholder =
        new(Color.FromArgb(255, 226, 231, 255)); // #E2E7FF
    private static readonly SolidColorBrush FieldBorderNormal =
        new(Color.FromArgb(255, 42, 47, 90));   // #2A2F5A
    private static readonly SolidColorBrush FieldBorderActive =
        new(Color.FromArgb(255, 139, 92, 246)); // #8B5CF6
    private static readonly SolidColorBrush ItemBgNormal =
        new(Color.FromArgb(0, 0, 0, 0));
    private static readonly SolidColorBrush ItemBgHover =
        new(Color.FromArgb(255, 26, 34, 71));   // #1A2247
    private static readonly SolidColorBrush ItemBgPressed =
        new(Color.FromArgb(255, 35, 44, 92));   // #232C5C

    // Lighting power brushes are local instances so the state
    // colour animation can never leak into shared resources.
    private readonly SolidColorBrush _powerBg =
        new(Color.FromArgb(255, 17, 24, 52));
    private readonly SolidColorBrush _powerBorder =
        new(Color.FromArgb(102, 138, 144, 181));
    private readonly SolidColorBrush _powerIcon =
        new(Color.FromArgb(255, 203, 213, 225));
    private Storyboard? _powerTransition;
    private LightingPowerState? _powerStateShown;

    public ProfileBarControl()
    {
        InitializeComponent();
        PowerControl.Background = _powerBg;
        PowerControl.BorderBrush = _powerBorder;
        PowerIcon.Stroke = _powerIcon;
        Loaded += async (_, _) =>
        {
            if (!_subscribed)
            {
                AppController.StateChanged += OnStateChanged;
                _subscribed = true;
            }
            SyncPowerControl(App.State);
            await RefreshProfilesAsync();
            RefreshButtons();
        };
        Unloaded += (_, _) =>
        {
            if (_subscribed)
            {
                AppController.StateChanged -= OnStateChanged;
                _subscribed = false;
            }
            _powerTransition?.Stop();
            _powerTransition = null;
        };
    }

    private void OnStateChanged() => DispatcherQueue.TryEnqueue(() =>
    {
        SyncPowerControl(App.State);
        RefreshButtons();
    });

    private async void PowerControl_Click(object sender, RoutedEventArgs e) =>
        await AppController.TogglePowerAsync();

    // ---------- profiles ----------

    private string TypedName
    {
        get
        {
            var text = (_selectedProfile ?? "").Trim();
            return string.Equals(text, EmptyProfileItem,
                StringComparison.OrdinalIgnoreCase) ? "" : text;
        }
    }

    private string? SelectedExisting =>
        _profiles.FirstOrDefault(p => string.Equals(
            p, TypedName, StringComparison.OrdinalIgnoreCase));

    private void UpdateSelectedText()
    {
        if (string.IsNullOrWhiteSpace(_selectedProfile))
        {
            ProfileSelectedText.Text = SelectPlaceholder;
            ProfileSelectedText.Foreground = SelectTextPlaceholder;
        }
        else
        {
            ProfileSelectedText.Text = _selectedProfile;
            ProfileSelectedText.Foreground = SelectTextNormal;
        }
    }

    private void SetMessage(string? message)
    {
        ProfileMessage.Text = message ?? "";
        ProfileMessage.Visibility = string.IsNullOrEmpty(message)
            ? Visibility.Collapsed : Visibility.Visible;
    }

    /// <summary>Profile name/status line inside the bar: the
    /// same profile text Sync Center showed (Dawood,
    /// 2026-12-17 13:30) -- selected profile label
    /// (name, "name \u00b7 local look", "last \u00b7 automatic"),
    /// the saved-profile list when none is selected, or the
    /// old empty-state text. Refreshed on select/save/import
    /// through RefreshButtons.</summary>
    private void UpdateProfileStatus()
    {
        string Label(string profile)
        {
            if (string.Equals(profile, "last",
                    StringComparison.OrdinalIgnoreCase))
                return "last \u00b7 automatic";
            var isEngine = _engineProfiles.Contains(
                profile, StringComparer.OrdinalIgnoreCase);
            var label = isEngine ? profile : $"{profile} \u00b7 local look";
            if (_localDocs.TryGetValue(profile, out var doc) &&
                doc.Favourite)
                label += " \u00b7 favourite";
            return label;
        }
        if (_profiles.Count == 0)
        {
            ProfileStatus.Text =
                App.State.BackendUnavailable || App.State.Detect is null
                    ? "Profiles could not be loaded: the Neuro Engine " +
                      "is not connected. This does not mean no " +
                      "profiles are saved."
                    : "No saved profiles yet. Set an effect in Lighting Studio, " +
                      "select your devices, then save it here.";
            return;
        }
        ProfileStatus.Text = SelectedExisting is { } selected
            ? Label(selected)
            : "Saved profiles: " +
              string.Join(", ", _profiles.Select(Label));
    }

    private void RefreshButtons()
    {
        UpdateProfileStatus();
        // Dawood 2026-12-17: clicking Save/Export/Import/select
        // must never grey the bar. The buttons stay enabled and
        // full-strength at all times; re-entry while an operation
        // runs is refused by the _busy guard in each handler
        // (with a message), never by disabling the control.
        ExportProfileButton.IsEnabled = true;
        SaveProfileButton.IsEnabled = true;
        ImportProfileButton.IsEnabled = true;
        ProfileSelectButton.IsEnabled = true;
    }

    private async Task RefreshProfilesAsync(string? select = null)
    {
        var generation = ++_loadGeneration;
        var engineLoaded = (await App.Engine.ProfileListAsync())
            .Where(name => !string.IsNullOrWhiteSpace(name) &&
                           name.Length <= 64)
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .Take(ProfileDocumentStore.MaxProfiles)
            .ToList();
        if (generation != _loadGeneration) return;
        _engineProfiles = engineLoaded;
        var docStore = ProfileDocumentStore.Load();
        _localDocs = docStore.Documents;
        _profiles = PageHelpers.MergeProfileList(
            _engineProfiles, _localDocs);
        var keep = select ?? TypedName;
        _selectedProfile = !string.IsNullOrWhiteSpace(keep)
            ? _profiles.FirstOrDefault(p => string.Equals(
                p, keep, StringComparison.OrdinalIgnoreCase))
            : null;
        UpdateSelectedText();
        BuildProfileFlyoutItems();
        RefreshButtons();
    }

    private void UpdateFieldBorder() =>
        ProfileFieldBorder.BorderBrush =
            _fieldHovered || _fieldFocused || _dropDownOpen
                ? FieldBorderActive
                : FieldBorderNormal;

    private void ProfileField_PointerEntered(object sender, Microsoft.UI.Xaml.Input.PointerRoutedEventArgs e)
    {
        _fieldHovered = true;
        UpdateFieldBorder();
    }

    private void ProfileField_PointerExited(object sender, Microsoft.UI.Xaml.Input.PointerRoutedEventArgs e)
    {
        _fieldHovered = false;
        UpdateFieldBorder();
    }

    private void ProfileSelect_GotFocus(object sender, RoutedEventArgs e)
    {
        _fieldFocused = true;
        UpdateFieldBorder();
    }

    private void ProfileSelect_LostFocus(object sender, RoutedEventArgs e)
    {
        _fieldFocused = false;
        UpdateFieldBorder();
    }

    private void ProfileDropDownButton_Click(object sender, RoutedEventArgs e)
    {
        BuildProfileFlyoutItems();
        ProfileFlyout.ShowAt(ProfileFieldBorder);
    }

    private void BuildProfileFlyoutItems()
    {
        ProfileFlyoutItems.Children.Clear();
        var width = Math.Max(208, ProfileFieldBorder.ActualWidth - 14);
        ProfileFlyoutItems.Width = width;
        var items = _profiles.Count > 0
            ? _profiles
            : new List<string> { EmptyProfileItem };
        var selected = SelectedExisting;
        foreach (var entry in items)
        {
            var isEmpty = string.Equals(entry, EmptyProfileItem,
                StringComparison.OrdinalIgnoreCase);
            var isSelected = !isEmpty && selected is not null &&
                string.Equals(entry, selected, StringComparison.OrdinalIgnoreCase);
            var label = new TextBlock
            {
                Text = entry,
                FontSize = 14,
                FontWeight = Microsoft.UI.Text.FontWeights.SemiBold,
                Foreground = new SolidColorBrush(isEmpty
                    ? Color.FromArgb(255, 226, 231, 255)
                    : Color.FromArgb(255, 244, 245, 255)),
                VerticalAlignment = VerticalAlignment.Center,
                TextTrimming = TextTrimming.CharacterEllipsis
            };
            var row = new Button
            {
                Content = label,
                MinHeight = 44,
                HorizontalAlignment = HorizontalAlignment.Stretch,
                HorizontalContentAlignment = HorizontalAlignment.Left,
                VerticalContentAlignment = VerticalAlignment.Center,
                Padding = new Thickness(14, 0, 14, 0),
                CornerRadius = new CornerRadius(10),
                BorderThickness = new Thickness(0),
                Background = isSelected ? ItemBgHover : ItemBgNormal
            };
            if (!isSelected)
            {
                row.PointerEntered += (_, _) => row.Background = ItemBgHover;
                row.PointerExited += (_, _) => row.Background = ItemBgNormal;
                row.PointerPressed += (_, _) => row.Background = ItemBgPressed;
            }
            var captured = entry;
            row.Click += (_, _) =>
            {
                ProfileFlyout.Hide();
                if (_busy) return;
                if (string.Equals(captured, EmptyProfileItem,
                        StringComparison.OrdinalIgnoreCase))
                {
                    _selectedProfile = null;
                    UpdateSelectedText();
                    RefreshButtons();
                    return;
                }
                _selectedProfile = captured;
                UpdateSelectedText();
                RefreshButtons();
                if (_profiles.Contains(captured,
                        StringComparer.OrdinalIgnoreCase))
                    _ = LoadProfileAsync(captured);
            };
            ProfileFlyoutItems.Children.Add(row);
        }
    }

    // While the dropdown is open it covers the status line
    // under the bar; fade that line out (layout stays put, so
    // nothing jumps) instead of leaving cut text peeking out
    // from behind the popup (Dawood, 2026-12-17).
    private void ProfileCombo_DropDownOpened(object sender, object e)
    {
        _dropDownOpen = true;
        UpdateFieldBorder();
        ProfileStatus.Opacity = 0;
        ProfileMessage.Opacity = 0;
    }

    private void ProfileCombo_DropDownClosed(object sender, object e)
    {
        _dropDownOpen = false;
        UpdateFieldBorder();
        ProfileStatus.Opacity = 1;
        ProfileMessage.Opacity = 1;
    }

    private async Task LoadProfileAsync(string name)
    {
        if (_busy) return;
        var doc = ProfileDocumentStore.Get(name);
        if (doc is not null)
        {
            var authorised = App.State.Detect?.ControllableChannels
                ?? new List<string>();
            if (doc.TryApplyToState(App.State, authorised,
                    App.State.Detect?.Effects, out var err))
            {
                SetMessage(
                    $"Loaded profile \"{name}\" into the preview. " +
                    "Press Apply to device to send it to the lights.");
                AppController.Notify();
            }
            else
            {
                SetMessage(err ??
                    $"Profile \"{name}\" could not be loaded; " +
                    "nothing was applied.");
            }
            RefreshButtons();
            return;
        }
        // Engine-only profile (no local look document): the
        // shared engine profile-apply route, which refuses a
        // legacy gradient profile whole and only counts
        // engine-confirmed channels.
        var requested = App.State.Selected
            .Distinct(StringComparer.Ordinal).ToArray();
        if (requested.Length == 0)
        {
            SetMessage("Select a device zone first \u2014 only " +
                "zones the Neuro Engine authorised can be controlled.");
            return;
        }
        _busy = true;
        RefreshButtons();
        try
        {
            var outcome = await PageHelpers.ApplyProfileAsync(
                name, requested);
            SetMessage(outcome.Message);
        }
        finally
        {
            _busy = false;
            RefreshButtons();
        }
    }

    private async void SaveProfile_Click(object sender, RoutedEventArgs e)
    {
        if (_busy) { SetMessage("Wait for the current profile action to finish."); return; }

        var nameBox = new TextBox
        {
            Header = "Profile name",
            Text = _selectedProfile ?? "",
            PlaceholderText = "Enter a profile name",
            Background = new SolidColorBrush(Color.FromArgb(255, 26, 34, 71)),
            Foreground = SelectTextNormal,
            BorderBrush = FieldBorderNormal,
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(10),
            MinWidth = 300
        };
        var errorText = new TextBlock
        {
            FontSize = 12,
            Foreground = new SolidColorBrush(Color.FromArgb(255, 252, 165, 165)),
            TextWrapping = TextWrapping.Wrap,
            Visibility = Visibility.Collapsed
        };
        var panel = new StackPanel { Spacing = 10 };
        panel.Children.Add(nameBox);
        panel.Children.Add(errorText);

        var dialog = new ContentDialog
        {
            Title = "Save profile",
            Content = panel,
            PrimaryButtonText = "Save",
            CloseButtonText = "Cancel",
            DefaultButton = ContentDialogButton.Primary,
            Background = new SolidColorBrush(Color.FromArgb(255, 17, 24, 52)), // #111834
            BorderBrush = FieldBorderNormal,                                  // #2A2F5A
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(12),
            XamlRoot = XamlRoot
        };

        string? confirmedOverwriteFor = null;
        string name = "";
        nameBox.TextChanged += (_, _) =>
        {
            if (errorText.Visibility == Visibility.Visible)
                errorText.Visibility = Visibility.Collapsed;
            if (confirmedOverwriteFor is not null &&
                !string.Equals(nameBox.Text.Trim(), confirmedOverwriteFor,
                    StringComparison.OrdinalIgnoreCase))
            {
                confirmedOverwriteFor = null;
                dialog.PrimaryButtonText = "Save";
            }
        };
        dialog.PrimaryButtonClick += (_, args) =>
        {
            var raw = (nameBox.Text ?? "").Trim();
            if (string.IsNullOrEmpty(raw))
            {
                args.Cancel = true;
                errorText.Text = "Enter a profile name before saving.";
                errorText.Foreground = new SolidColorBrush(Color.FromArgb(255, 252, 165, 165));
                errorText.Visibility = Visibility.Visible;
                return;
            }
            if (LightingProfileDocument.ValidateName(raw, out var validated) is { } nameError)
            {
                args.Cancel = true;
                errorText.Text = nameError;
                errorText.Foreground = new SolidColorBrush(Color.FromArgb(255, 252, 165, 165));
                errorText.Visibility = Visibility.Visible;
                return;
            }
            var exists = _profiles.Any(p => string.Equals(
                p, validated, StringComparison.OrdinalIgnoreCase));
            if (exists && !string.Equals(confirmedOverwriteFor, validated,
                    StringComparison.OrdinalIgnoreCase))
            {
                args.Cancel = true;
                confirmedOverwriteFor = validated;
                dialog.PrimaryButtonText = "Overwrite";
                errorText.Text = $"A profile named \"{validated}\" already exists. Press Overwrite to replace it.";
                errorText.Foreground = new SolidColorBrush(Color.FromArgb(255, 253, 224, 71));
                errorText.Visibility = Visibility.Visible;
                return;
            }
            name = validated;
        };

        ContentDialogResult result;
        try
        {
            result = await dialog.ShowAsync();
        }
        finally
        {
            DispatcherQueue.TryEnqueue(() =>
                SaveProfileButton.Focus(FocusState.Programmatic));
        }
        if (result != ContentDialogResult.Primary || string.IsNullOrEmpty(name))
            return;

        if (App.State.Selected.Count == 0)
        {
            SetMessage(
                "Select at least one device before saving a profile.");
            return;
        }
        if (EffectRegistry.DraftError(App.State) is { } draftError)
        {
            SetMessage(draftError + " The profile was not saved.");
            return;
        }
        // Persist locally even if the engine is paused/unavailable or the
        // selected effect is preview-only, so profiles always save to
        // profile-documents.json / profile-looks.json and survive restarts.
        var backendEffect = App.State.BackendEffectName(App.State.Effect);
        var docEffect = backendEffect ?? EffectRegistry.Definition(App.State.Effect).BackendName;
        var document = LightingProfileDocument.FromState(
            name, App.State, docEffect, out var captureError);
        if (document is null)
        {
            SetMessage(captureError ?? "The profile was not saved.");
            return;
        }
        _busy = true;
        RefreshButtons();
        try
        {
            var localError = ProfileDocumentStore.Save(document);
            if (localError is not null)
            {
                SetMessage($"Profile was not saved: {localError}");
                return;
            }
            PageHelpers.SaveProfileMirror(name);

            if (backendEffect is not null)
            {
                var (ok, error) = await App.Engine.ProfileSaveAsync(
                    name, App.State, backendEffect,
                    OwnerOperationContext.Explicit("profile-save"));
                SetMessage(ok
                    ? $"Saved profile \"{name}\"."
                    : $"Saved profile \"{name}\" locally (engine not updated: {error ?? "unavailable"}).");
            }
            else
            {
                SetMessage($"Saved profile \"{name}\" locally (preview-only effect).");
            }
        }
        finally
        {
            _busy = false;
        }
        await RefreshProfilesAsync(name);
    }

    private async void ExportProfile_Click(object sender, RoutedEventArgs e)
    {
        if (_busy) { SetMessage("Wait for the current profile action to finish."); return; }
        if (SelectedExisting is not { } name)
        {
            SetMessage("Select a saved profile first, then Export.");
            return;
        }
        _busy = true;
        RefreshButtons();
        try
        {
            var (_, msg) = await PageHelpers.ExportProfileDialogAsync(
                XamlRoot, name);
            if (!string.IsNullOrEmpty(msg)) SetMessage(msg);
        }
        finally
        {
            _busy = false;
            RefreshButtons();
        }
    }

    private async void ImportProfile_Click(object sender, RoutedEventArgs e)
    {
        if (_busy) { SetMessage("Wait for the current profile action to finish."); return; }
        _busy = true;
        RefreshButtons();
        try
        {
            var (ok, msg) = await PageHelpers.ImportProfileDialogAsync(
                XamlRoot);
            if (!string.IsNullOrEmpty(msg)) SetMessage(msg);
            if (ok) await RefreshProfilesAsync();
        }
        finally
        {
            _busy = false;
            RefreshButtons();
        }
    }

    // Lighting power control: every visual comes from the one
    // authoritative App.State.Power machine, so all pages agree
    // and navigation preserves the state. OFF neutral, ON
    // restrained purple, pending shows progress and disables
    // repeats, error restores the last confirmed label/surface
    // with an error border and a safe-retry name/tooltip, and
    // unknown/unavailable never borrow the on/off look. State
    // colours animate 180ms ease-in-out; reduced motion settles
    // instantly. No pulse, no glow, ever.
    private void SyncPowerControl(AppState s)
    {
        var power = s.Power;
        Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(
            PowerControl, power.AutomationName);
        var help = power.State switch
        {
            LightingPowerState.Error =>
                $"{power.ErrorReason} Activate to retry turning " +
                $"lighting {(power.FailedDirection == PowerDirection.On ? "on" : "off")}.",
            LightingPowerState.Unavailable =>
                power.UnavailableReason ?? "Lighting is unavailable.",
            LightingPowerState.TurningOn =>
                "Turning lighting on\u2026",
            LightingPowerState.TurningOff =>
                "Turning lighting off\u2026",
            LightingPowerState.ConfirmedOn =>
                "Turn lighting off. The last look and your " +
                "selection are preserved.",
            LightingPowerState.ConfirmedOff =>
                "Turn lighting on with the last confirmed look.",
            _ => "The lighting state is not confirmed yet. " +
                 "Activate to turn lighting on."
        };
        Microsoft.UI.Xaml.Automation.AutomationProperties.SetHelpText(
            PowerControl, help);
        ToolTipService.SetToolTip(PowerControl, help);

        // No icon/progress-ring swap: swapping the glyph while
        // pending made the button flicker. The power icon stays
        // and its colour animates slowly to green instead.
        PowerProgress.Visibility = Visibility.Collapsed;
        PowerProgress.IsActive = false;
        PowerIconBox.Visibility = Visibility.Visible;
        // Pending disables repeats; unavailable has nothing to
        // command. Space/Enter are the native Button keys and
        // the template focus ring stays visible.
        PowerControl.IsEnabled =
            power.ClickDirection is not null && !s.Applying;

        var (bg, border, icon) = power.State switch
        {
            LightingPowerState.ConfirmedOn => (
                Color.FromArgb(255, 22, 163, 74),
                Color.FromArgb(255, 34, 197, 94),
                Color.FromArgb(255, 255, 255, 255)),
            // Turning on already moves toward green so the ON
            // animation is one slow green fade, never a purple
            // flash followed by a green jump.
            LightingPowerState.TurningOn => (
                Color.FromArgb(255, 21, 128, 61),
                Color.FromArgb(200, 34, 197, 94),
                Color.FromArgb(255, 240, 253, 244)),
            LightingPowerState.TurningOff => (
                Color.FromArgb(255, 5, 5, 8),
                Color.FromArgb(255, 42, 47, 90),
                Color.FromArgb(255, 148, 163, 184)),
            LightingPowerState.Error => (
                power.LastConfirmedOn == true
                    ? Color.FromArgb(255, 22, 163, 74)
                    : Color.FromArgb(255, 5, 5, 8),
                Color.FromArgb(153, 239, 68, 68),
                power.LastConfirmedOn == true
                    ? Color.FromArgb(255, 255, 255, 255)
                    : Color.FromArgb(255, 148, 163, 184)),
            LightingPowerState.ConfirmedOff => (
                Color.FromArgb(255, 5, 5, 8),
                Color.FromArgb(255, 42, 47, 90),
                Color.FromArgb(255, 148, 163, 184)),
            LightingPowerState.Unavailable => (
                Color.FromArgb(255, 5, 5, 8),
                Color.FromArgb(255, 42, 47, 90),
                Color.FromArgb(255, 100, 116, 139)),
            _ => (
                Color.FromArgb(255, 5, 5, 8),
                Color.FromArgb(255, 42, 47, 90),
                Color.FromArgb(255, 148, 163, 184))
        };
        var stateChanged = _powerStateShown != power.State;
        _powerStateShown = power.State;
        // A same-state notify (preview tick, detection refresh)
        // must not stop a running colour transition and snap
        // to the final colour: that snap was the flicker.
        if (!stateChanged && _powerTransition is not null)
            return;
        _powerTransition?.Stop();
        _powerTransition = null;
        var animations = true;
        try { animations = new UISettings().AnimationsEnabled; }
        catch { /* default to enabled */ }
        if (!animations || !stateChanged)
        {
            _powerBg.Color = bg;
            _powerBorder.Color = border;
            _powerIcon.Color = Color.FromArgb(255, 255, 255, 255);
            return;
        }
        var storyboard = new Storyboard();
        foreach (var (brush, target) in new[]
                 { (_powerBg, bg), (_powerBorder, border),
                   (_powerIcon, icon) })
        {
            if (brush.Color == target) continue;
            var anim = new ColorAnimation
            {
                To = target,
                // Slow green ON (and equally slow fade back
                // off): 700ms ease-in-out, no flicker.
                Duration = new Duration(
                    TimeSpan.FromMilliseconds(700)),
                EasingFunction = new CubicEase
                    { EasingMode = EasingMode.EaseInOut }
            };
            Storyboard.SetTarget(anim, brush);
            Storyboard.SetTargetProperty(anim, "Color");
            storyboard.Children.Add(anim);
        }
        if (storyboard.Children.Count == 0) return;
        _powerTransition = storyboard;
        storyboard.Completed += (_, _) =>
        {
            _powerBg.Color = bg;
            _powerBorder.Color = border;
            _powerIcon.Color = Color.FromArgb(255, 255, 255, 255);
            if (ReferenceEquals(_powerTransition, storyboard))
                _powerTransition = null;
        };
        storyboard.Begin();
    }
}
