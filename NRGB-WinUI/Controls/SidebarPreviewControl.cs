using System.Linq;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using NrgbWinUI.Models;
using NrgbWinUI.Pages;
using NrgbWinUI.Services;
using Windows.UI;
using Windows.UI.ViewManagement;

namespace NrgbWinUI.Controls;

/// <summary>
/// Sidebar preview, v1.4 look restored (Dawood, 2026-12-17):
/// the whole box is filled with the effect, no LED dots.
/// Rainbow Wave is a sliding rainbow gradient, Spectrum Cycle
/// is one full-fill colour whose hue rotates, Static is solid,
/// Breathing pulses 0.25 to 1, Comet / Star Chase is a
/// travelling picked-colour head with a fading tail, and the
/// generated effects are sampled across the box as a gradient.
/// Exact colour and the exact brightness scale stay (v1.7/v2.2),
/// and lights OFF shows dark. Repaints run at about 60fps;
/// only Low CPU mode steps them down. Reduced motion freezes
/// the preview on a static frame. The caption under the box
/// is the shell's, not this control's.
/// </summary>
public sealed class SidebarPreviewControl : UserControl
{
    private static readonly string[] RainbowStops =
        { "#FF0000", "#FF7A00", "#FFFF00", "#00E65C", "#00E5FF", "#0057FF", "#A020F0", "#FF4FA3", "#FF0000" };

    private readonly Border _fill = new();

    private AppState? _state;
    private double _phase;
    private double _timeSeconds;
    private double _generatedCycles;
    private DateTime _last = DateTime.UtcNow;
    private DateTime _lastRender = DateTime.MinValue;
    private bool _subscribed;
    private bool _animationsEnabled = true;
    private string? _staticSignature;
    private DateTime _lastMotionCheck = DateTime.MinValue;
    private string? _lastSetSignature;

    public SidebarPreviewControl()
    {
        // v1.4 full-fill box; corner sits inside the shell's
        // rounded preview border.
        _fill.CornerRadius = new CornerRadius(11);
        Content = _fill;
        Loaded += (_, _) => Subscribe();
        Unloaded += (_, _) => Unsubscribe();
    }

    public void SetState(AppState s)
    {
        _state = s;
        // Animated effects repaint in the frame loop; a notify
        // with no visible change (or while unloaded, where the
        // next Subscribe renders) must not allocate a new brush.
        var signature = StateSignature(s);
        if (!_subscribed || signature == _lastSetSignature) return;
        _lastSetSignature = signature;
        Render();
    }

    private static string StateSignature(AppState s) =>
        $"{s.LightingEnabled}|{s.Effect}|{s.Color}|" +
        $"{s.Brightness}|{s.Speed}|{s.ExactColourMode}|{s.ColourSaturation}|" +
        $"{s.ColourLightness}|{s.Gamma}|{s.RedGain}|{s.GreenGain}|" +
        $"{s.BlueGain}";

    private void Subscribe()
    {
        if (_subscribed) return;
        _subscribed = true;
        _last = DateTime.UtcNow;
        _animationsEnabled = AnimationsEnabled();
        CompositionTarget.Rendering += OnFrame;
        Render();
    }

    private void Unsubscribe()
    {
        if (!_subscribed) return;
        _subscribed = false;
        _lastSetSignature = null;
        _staticSignature = null;
        CompositionTarget.Rendering -= OnFrame;
    }

    private void OnFrame(object? sender, object e)
    {
        if (Visibility != Visibility.Visible || ActualWidth <= 0) return;
        if (MainWindow.Instance?.AppWindow.IsVisible == false) return;
        var now = DateTime.UtcNow;
        // Reduced-motion is a live system setting: re-check about
        // once a second instead of caching it at load forever.
        if ((now - _lastMotionCheck).TotalSeconds >= 1)
        {
            _lastMotionCheck = now;
            var enabled = AnimationsEnabled();
            if (enabled != _animationsEnabled)
            {
                _animationsEnabled = enabled;
                _last = now; // resume without a phase jump
                _staticSignature = null;
                Render(); // one correct static/animated frame
            }
        }
        // Reduced motion: one static frame, no phase advance.
        if (!_animationsEnabled) return;
        // Vsync-paced; Low CPU caps ~30fps.
        var frameTime = (e as RenderingEventArgs)?.RenderingTime
            ?? TimeSpan.FromTicks(now.Ticks);
        if (SettingsStore.Current.LowCpu &&
            (now - _lastRender).TotalMilliseconds < 33) return;
        _lastRender = now;
        _last = now;
        // Static/off preview does not move: skip the per-frame
        // brush allocation until the visible state changes.
        var s = _state;
        if (s is not null && s.Effect == EffectId.Static)
        {
            var signature = $"{s.LightingEnabled}|{s.Effect}|" +
                $"{s.Color}|{s.Brightness}|" +
                $"{s.ExactColourMode}|{s.ColourSaturation}|{s.ColourLightness}|" +
                $"{s.Gamma}|{s.RedGain}|{s.GreenGain}|{s.BlueGain}";
            if (signature == _staticSignature) return;
            _staticSignature = signature;
            Render();
            return;
        }
        _staticSignature = null;
        var speed = _state?.Speed ?? 50;
        AdvanceClock(frameTime, speed);
        Render();
    }

    private TimeSpan _lastFrameTime;
    private void AdvanceClock(TimeSpan frameTime, double speed)
    {
        var dt = _lastFrameTime == TimeSpan.Zero
            ? 0 : (frameTime - _lastFrameTime).TotalSeconds;
        _lastFrameTime = frameTime;
        dt = Math.Clamp(dt, 0, 0.1);
        _timeSeconds += dt;
        _generatedCycles += dt * (0.02 + Math.Pow(Math.Clamp(speed,0,100)/100.0, 1.5) * 0.48);
        // Same pace as the old shared clock: speed 50 = one
        // cycle in about 6 seconds. Incremental, so a speed
        // change continues from here instead of jumping.
        _phase = (_phase + dt * (0.04 + speed / 100.0 * 0.26)) % 1.0;
    }

    private static bool AnimationsEnabled()
    {
        try { return new UISettings().AnimationsEnabled; }
        catch { return true; }
    }

    /// <summary>
    /// Sliding gradient, the background-size 200% slide equivalent:
    /// gradient coordinates shift with the phase and wrap seamlessly
    /// because the first and last stops match.
    /// </summary>
    private LinearGradientBrush SlidingGradient(IReadOnlyList<(Color Colour, double Offset)> stops)
    {
        var brush = new LinearGradientBrush
        {
            StartPoint = new Windows.Foundation.Point(-_phase, 0),
            EndPoint = new Windows.Foundation.Point(2 - _phase, 0)
        };
        foreach (var (colour, offset) in stops)
        {
            brush.GradientStops.Add(new GradientStop
            {
                Color = colour,
                Offset = offset * 0.5
            });
            brush.GradientStops.Add(new GradientStop
            {
                Color = colour,
                Offset = offset * 0.5 + 0.5
            });
        }
        return brush;
    }

    private static List<(Color, double)> EvenStops(IEnumerable<Color> colours)
    {
        var list = colours.ToList();
        return list
            .Select((c, i) => (c, list.Count == 1 ? 0 : i / (double)(list.Count - 1)))
            .ToList();
    }

    private void Render()
    {
        var s = _state;
        if (s is null) return;
        _fill.Opacity = 1;
        // Lights off: the preview shows off, not the last colour.
        if (!s.LightingEnabled)
        {
            _fill.Background = new SolidColorBrush(
                Color.FromArgb(255, 26, 34, 71));
            return;
        }
        // Asal rang: picked colour through the colour engine
        // (identity in exact mode), then the exact brightness
        // scale the hardware output uses.
        Color Scale(Color c, double scale) =>
            PageHelpers.ToColor(ColourEngine.ApplyBrightness(
                new RgbColour(c.R, c.G, c.B), scale * 100));
        var colour = Scale(PageHelpers.ApplyEngine(
            PageHelpers.ParseHex(s.Color), s), s.Brightness / 100.0);

        if (ColourEngine.IsGenerated(s.Effect))
        {
            // v1.4: sampled across the box (24 samples) as one
            // gradient fill. Brightness is inside
            // EffectColourAt, so it is never doubled.
            var samples = Enumerable.Range(0, 24)
                .Select(i => PageHelpers.ApplyEngine(
                    PageHelpers.ToColor(ColourEngine.EffectColourAt(
                        s.Effect, _generatedCycles / (0.02 + Math.Pow(Math.Clamp(s.Speed,0,100)/100.0, 1.5) * 0.48), i, 24,
                        s.Speed, s.Brightness)), s))
                .ToList();
            var brush = new LinearGradientBrush
            {
                StartPoint = new Windows.Foundation.Point(0.01, 0),
                EndPoint = new Windows.Foundation.Point(1, 0)
            };
            foreach (var (sample, offset) in EvenStops(samples))
                brush.GradientStops.Add(new GradientStop
                {
                    Color = sample,
                    Offset = offset
                });
            _fill.Background = brush;
            return;
        }
        if (s.Effect == EffectId.SpectrumCycle)
        {
            // Full-fill single colour, hue rotating smoothly.
            _fill.Background = new SolidColorBrush(
                Scale(PageHelpers.ApplyEngine(
                    PageHelpers.Hsl(-_phase * 360, 1, 0.5), s),
                    s.Brightness / 100.0));
            return;
        }
        if (s.Effect == EffectId.Static)
        {
            _fill.Background = new SolidColorBrush(colour);
            return;
        }
        if (s.Effect == EffectId.Breathing)
        {
            var pulse = 0.25 + 0.75 *
                (0.5 - 0.5 * Math.Cos(_phase * Math.PI * 2));
            _fill.Background = new SolidColorBrush(
                Scale(PageHelpers.ApplyEngine(
                    PageHelpers.ParseHex(s.Color), s),
                    s.Brightness / 100.0 * pulse));
            return;
        }
        if (s.Effect == EffectId.Comet || s.Effect == EffectId.StarChase)
        {
            // v1.4 Comet: travelling head, transparent, faint
            // tail, picked colour, white-lit tip, transparent.
            var head = _phase;
            var tail = s.Effect == EffectId.Comet ? 0.55 : 0.45;
            Color Fade(double alpha) => Color.FromArgb(
                (byte)Math.Round(alpha * 255), colour.R, colour.G, colour.B);
            var tip = Color.FromArgb(255,
                (byte)(colour.R + (255 - colour.R) * 0.35),
                (byte)(colour.G + (255 - colour.G) * 0.35),
                (byte)(colour.B + (255 - colour.B) * 0.35));
            var brush = new LinearGradientBrush
            {
                StartPoint = new Windows.Foundation.Point(0.01, 0),
                EndPoint = new Windows.Foundation.Point(1, 0)
            };
            void Stop(Color c, double offset) => brush.GradientStops.Add(
                new GradientStop
                {
                    Color = c,
                    Offset = Math.Clamp(offset, 0, 1)
                });
            Stop(Fade(0), head - tail);
            Stop(Fade(0.25), head - 0.2);
            Stop(colour, head);
            Stop(tip, head + 0.07);
            Stop(Fade(0), head + 0.2);
            _fill.Background = brush;
            return;
        }

        // Rainbow Wave: sliding spectrum, colour-engine adjusted.
        var rainbow = RainbowStops
            .Select(hex => Scale(PageHelpers.ApplyEngine(
                PageHelpers.ParseHex(hex), s), s.Brightness / 100.0))
            .ToList();
        _fill.Background = SlidingGradient(EvenStops(rainbow));
    }
}
