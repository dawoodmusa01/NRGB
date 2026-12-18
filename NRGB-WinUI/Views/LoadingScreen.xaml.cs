using System.Numerics;
using Microsoft.UI.Composition;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Shapes;
using NrgbWinUI.Services;
using Windows.UI;
using Windows.UI.ViewManagement;

namespace NrgbWinUI.Views;

/// <summary>
/// Approved splash, Electron splash-screen.tsx exactly: near-black
/// #05070F with deep violet aurora, gradient italic logo, tracked
/// tagline with fading side lines, ONE thin rainbow wave line
/// (halo + tapered white-lifted core, spectrum travelling, ends
/// fading, slow breathing), bold LOADING with no dots over the real
/// boot status (Initializing Neuro Engine / Detecting hardware /
/// Preparing dashboard). Entrance rise 1.6s staggered 0 / 0.35 /
/// 0.7s; minimum visible 3.5s from first paint, then a 500ms fade;
/// longer boot stays; an error with Retry is shown immediately and
/// is never delayed by the stagger or the minimum. Reduced motion:
/// no rise, static wave frame.
/// </summary>
public sealed partial class LoadingScreen : UserControl
{
    public event Action? BootFinished;

    private const int WaveSegments = 180;
    private double _waveWidth = 672;   // max-w-2xl
    private double _waveHeight = 144;  // h-36, h-28 when narrow
    private readonly Line[] _waveHalo = new Line[WaveSegments];
    private readonly Line[] _waveCore = new Line[WaveSegments];
    private readonly SolidColorBrush[] _waveHaloBrush = new SolidColorBrush[WaveSegments];
    private readonly SolidColorBrush[] _waveCoreBrush = new SolidColorBrush[WaveSegments];

    // Electron SPECTRUM stops, exact.
    private static readonly (double R, double G, double B)[] Spectrum =
    {
        (255, 59, 48), (255, 138, 61), (255, 212, 59), (61, 220, 132),
        (45, 212, 191), (34, 211, 238), (47, 123, 255), (139, 92, 246),
        (217, 70, 239), (255, 46, 136)
    };

    private DateTime _shownAt = DateTime.UtcNow;
    private DateTime _retryAt = DateTime.MinValue;
    private DispatcherQueueTimer? _poll;
    private bool _bootDone;
    private bool _bootError;
    private bool _finished;
    private bool _waveSubscribed;
    private string _status = "Initializing Neuro Engine";
    private bool _sizeHandlerAttached;
    private Storyboard? _loadingRise;
    private Storyboard? _statusTransition;

    public LoadingScreen()
    {
        InitializeComponent();
        BuildWave();
        Loaded += OnLoaded;
        Unloaded += (_, _) => StopAll();
    }

    private void OnLoaded(object sender, RoutedEventArgs e)
    {
        ApplyResponsive(ActualWidth);
        if (!_sizeHandlerAttached)
        {
            _sizeHandlerAttached = true;
            SizeChanged += (_, e2) => ApplyResponsive(e2.NewSize.Width);
        }
        ApplyLogoGlow();
        ApplyWaveGlow();
        PlayEntrance();
        if (AnimationsEnabled())
        {
            if (!_waveSubscribed)
            {
                _waveSubscribed = true;
                CompositionTarget.Rendering += OnWaveFrame;
            }
        }
        else
        {
            // Reduced motion: one static frame, as Electron draws t=2.4.
            DrawWave(2.4);
        }
        _poll = DispatcherQueue.CreateTimer();
        _poll.Interval = TimeSpan.FromMilliseconds(200);
        _poll.Tick += (_, _) => PollBootState();
        _poll.Start();
        PollBootState();
    }

    private void StopAll()
    {
        _poll?.Stop();
        _loadingRise?.Stop();
        _statusTransition?.Stop();
        if (_waveSubscribed)
        {
            _waveSubscribed = false;
            CompositionTarget.Rendering -= OnWaveFrame;
        }
    }

    // ---------- Real boot state ----------
    private void PollBootState()
    {
        if (_finished) return;
        var s = App.State;
        var detect = s.Detect;

        if (detect is null)
        {
            _bootDone = false;
            _bootError = false;
            ShowLoading();
            // Initializing is the genuine first step and is shown
            // first; detection follows once the engine is up.
            SetStatus((DateTime.UtcNow - _shownAt).TotalMilliseconds < 1200
                ? "Initializing Neuro Engine"
                : "Detecting hardware");
            return;
        }

        // Backend unreachable is a boot error: stay with Retry, shown
        // at once. A merely absent controller is a real hardware
        // state shown on the dashboard banner, so boot completes.
        if (detect.BackendUnavailable)
        {
            _bootDone = false;
            _bootError = true;
            ShowError(s.Banner?.Detail ?? detect.Error ??
                      detect.StatusMessage ??
                      "The Neuro Engine could not be reached.");
            return;
        }

        _bootError = false;
        _bootDone = true;
        ShowLoading();
        SetStatus("Preparing dashboard");

        var minVisible = (DateTime.UtcNow - _shownAt).TotalMilliseconds >= 3500;
        var retrySettled = _retryAt == DateTime.MinValue ||
            (DateTime.UtcNow - _retryAt).TotalMilliseconds >= 800;
        if (minVisible && retrySettled)
            FadeOut();
    }

    private void ShowLoading()
    {
        LoadingPanel.Spacing = 10;
        LoadingText.Visibility = Visibility.Visible;
        ErrorTitle.Visibility = Visibility.Collapsed;
        RetryButton.Visibility = Visibility.Collapsed;
    }

    private void ShowError(string message)
    {
        // Error/Retry is never delayed: cancel the entrance stagger
        // for the loading block and freeze the wave, as Electron does.
        // Stopping the storyboard matters: setting Opacity alone is
        // overridden by the still-running rise animation.
        _loadingRise?.Stop();
        _loadingRise = null;
        LoadingPanel.Opacity = 1;
        LoadingPanel.Spacing = 12;
        LoadingTransform.Y = 0;
        LoadingText.Visibility = Visibility.Collapsed;
        ErrorTitle.Visibility = Visibility.Visible;
        RetryButton.Visibility = Visibility.Visible;
        if (_waveSubscribed)
        {
            _waveSubscribed = false;
            CompositionTarget.Rendering -= OnWaveFrame;
            DrawWave(2.4); // Electron frozen frame
        }
        SetStatus(message, animate: false);
        RetryButton.Focus(FocusState.Programmatic);
    }

    private async void Retry_Click(object sender, RoutedEventArgs e)
    {
        _bootError = false;
        _bootDone = false;
        // Full timing on retry: entrance stagger and the 3.5s
        // minimum run again from the retry, as on first show.
        _shownAt = DateTime.UtcNow;
        _retryAt = DateTime.UtcNow;
        ShowLoading();
        // Electron retry: logo and wave stay put, only the loading
        // block remounts and rises again (delay 0.7s). The 3.5s
        // minimum still reruns from the retry.
        LoadingPanel.Opacity = 0;
        LoadingTransform.Y = 14;
        if (AnimationsEnabled())
            _loadingRise = Rise(LoadingPanel, LoadingTransform, 0.7);
        else
        {
            LoadingPanel.Opacity = 1;
            LoadingTransform.Y = 0;
        }
        // Clear the stale result so the poll shows the real
        // in-progress state instead of re-showing the old error.
        App.State.Detect = null;
        _status = "";
        SetStatus("Initializing Neuro Engine");
        if (AnimationsEnabled() && !_waveSubscribed)
        {
            _waveSubscribed = true;
            CompositionTarget.Rendering += OnWaveFrame;
        }
        await NrgbWinUI.Pages.PageHelpers.RedetectPreservingAsync();
        // A successful splash retry re-attempts restore-last-look,
        // which could not run while the backend was unreachable.
        if (App.State.Detect is { BackendUnavailable: false,
                ControllerPresent: true })
            await SettingsStore.RestoreLastLookAsync();
        PollBootState();
    }

    private void SetStatus(string text, bool animate = true)
    {
        if (text == _status && animate) return;
        _status = text;
        BootStatus.Text = text;
        if (!animate)
        {
            BootStatus.Opacity = 1;
            StatusTransform.Y = 0;
            return;
        }
        if (!AnimationsEnabled()) return;
        // Electron nrgb-splash-status: 0.8s, translateY 6px -> 0,
        // cubic-bezier(0.2,0.7,0.2,1).
        var spline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.2, 0.7), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) };
        var fade = new DoubleAnimationUsingKeyFrames();
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero), Value = 0
        });
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(800)),
            Value = 1, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
        });
        Storyboard.SetTarget(fade, BootStatus);
        Storyboard.SetTargetProperty(fade, "Opacity");
        var rise = new DoubleAnimationUsingKeyFrames();
        rise.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero), Value = 6
        });
        rise.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(800)),
            Value = 0, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
        });
        Storyboard.SetTarget(rise, StatusTransform);
        Storyboard.SetTargetProperty(rise, "Y");
        _statusTransition?.Stop();
        _statusTransition = new Storyboard();
        _statusTransition.Children.Add(fade);
        _statusTransition.Children.Add(rise);
        _statusTransition.Begin();
    }

    private void FadeOut()
    {
        if (_finished || !_bootDone || _bootError) return;
        _finished = true;
        StopAll();
        if (!AnimationsEnabled())
        {
            BootFinished?.Invoke();
            return;
        }
        // 500ms fade, ease-out cubic-bezier(0,0,0.2,1).
        var fade = new DoubleAnimationUsingKeyFrames();
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero), Value = 1
        });
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(500)),
            Value = 0, KeySpline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.01, 0), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) }
        });
        Storyboard.SetTarget(fade, Root);
        Storyboard.SetTargetProperty(fade, "Opacity");
        var sb = new Storyboard();
        sb.Children.Add(fade);
        sb.Completed += (_, _) => BootFinished?.Invoke();
        sb.Begin();
    }

    // ---------- Entrance: rise 1.6s, staggered 0 / 0.35 / 0.7s ----------
    private void PlayEntrance()
    {
        if (!AnimationsEnabled())
        {
            LogoPanel.Opacity = 1;
            WaveCanvas.Opacity = 1;
            LoadingPanel.Opacity = 1;
            LogoTransform.Y = 0;
            WaveTransform.Y = 0;
            LoadingTransform.Y = 0;
            return;
        }
        Rise(LogoPanel, LogoTransform, 0);
        Rise(WaveCanvas, WaveTransform, 0.35);
        _loadingRise = Rise(LoadingPanel, LoadingTransform, 0.7);
    }

    private static Storyboard Rise(UIElement panel, TranslateTransform transform,
        double delaySeconds)
    {
        // Electron nrgb-splash-rise: 1.6s cubic-bezier(0.2,0.7,0.2,1),
        // opacity 0 -> 1, translateY 14px -> 0.
        var spline = new KeySpline { ControlPoint1 = new Windows.Foundation.Point(0.2, 0.7), ControlPoint2 = new Windows.Foundation.Point(0.2, 1) };
        var fade = new DoubleAnimationUsingKeyFrames
        {
            BeginTime = TimeSpan.FromSeconds(delaySeconds)
        };
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero), Value = 0
        });
        fade.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(1600)),
            Value = 1, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
        });
        Storyboard.SetTarget(fade, panel);
        Storyboard.SetTargetProperty(fade, "Opacity");
        var rise = new DoubleAnimationUsingKeyFrames
        {
            BeginTime = TimeSpan.FromSeconds(delaySeconds)
        };
        rise.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.Zero), Value = 14
        });
        rise.KeyFrames.Add(new SplineDoubleKeyFrame
        {
            KeyTime = KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(1600)),
            Value = 0, KeySpline = new KeySpline { ControlPoint1 = spline.ControlPoint1, ControlPoint2 = spline.ControlPoint2 }
        });
        Storyboard.SetTarget(rise, transform);
        Storyboard.SetTargetProperty(rise, "Y");
        var sb = new Storyboard();
        sb.Children.Add(fade);
        sb.Children.Add(rise);
        sb.Begin();
        return sb;
    }

    // Small windows: logo text-7xl, wave h-28 and full width
    // minus page padding, LOADING text-base (Electron sm: sizes).
    private void ApplyResponsive(double width)
    {
        if (width <= 0) return;
        var small = width < 640;
        var logoSize = small ? 72 : 88;
        LogoMark.LogoFontSize = logoSize;
        LoadingText.FontSize = small ? 16 : 18;
        _waveWidth = Math.Max(240, Math.Min(672, width - 48));
        _waveHeight = small ? 112 : 144;
        WaveCanvas.Width = _waveWidth;
        WaveCanvas.Height = _waveHeight;
        DrawWave((DateTime.UtcNow - _shownAt).TotalSeconds);
    }

    // Halo blur/glow pass: violet drop shadow under the wave
    // canvas (Electron shadowBlur height*0.22, rgba violet .35).
    private void ApplyWaveGlow()
    {
        try
        {
            var visual = ElementCompositionPreview.GetElementVisual(WaveCanvas);
            var shadow = visual.Compositor.CreateDropShadow();
            shadow.BlurRadius = (float)(_waveHeight * 0.22);
            shadow.Offset = new Vector3(0, 0, 0);
            shadow.Opacity = 0.35f;
            shadow.Color = Color.FromArgb(255, 139, 92, 246);
            if (visual is Microsoft.UI.Composition.SpriteVisual spriteVisual) spriteVisual.Shadow = shadow;
        }
        catch
        {
            // Glow is decoration; never break the splash for it.
        }
    }

    private void ApplyLogoGlow()
    {
        try
        {
            // Electron drop-shadow(0 0 26px rgba(139,92,246,0.45)).
            var visual = ElementCompositionPreview.GetElementVisual(LogoPanel);
            var shadow = visual.Compositor.CreateDropShadow();
            shadow.BlurRadius = 26f;
            shadow.Offset = new Vector3(0, 0, 0);
            shadow.Opacity = 0.45f;
            shadow.Color = Color.FromArgb(255, 139, 92, 246);
            if (visual is Microsoft.UI.Composition.SpriteVisual spriteVisual) spriteVisual.Shadow = shadow;
        }
        catch
        {
            // Glow is decoration; never break the splash for it.
        }
    }

    private static bool AnimationsEnabled()
    {
        try { return new UISettings().AnimationsEnabled; }
        catch { return true; }
    }

    // ---------- One thin rainbow wave line (Electron drawWaveLine) ----------
    private void BuildWave()
    {
        for (var i = 0; i < WaveSegments; i++)
        {
            _waveHaloBrush[i] = new SolidColorBrush();
            _waveCoreBrush[i] = new SolidColorBrush();
            _waveHalo[i] = new Line
            {
                Stroke = _waveHaloBrush[i],
                StrokeThickness = Math.Max(4, _waveHeight * 0.07),
                StrokeStartLineCap = PenLineCap.Round,
                StrokeEndLineCap = PenLineCap.Round
            };
            _waveCore[i] = new Line
            {
                Stroke = _waveCoreBrush[i],
                StrokeThickness = Math.Max(2, _waveHeight * 0.034),
                StrokeStartLineCap = PenLineCap.Round,
                StrokeEndLineCap = PenLineCap.Round
            };
            WaveCanvas.Children.Add(_waveHalo[i]);
            WaveCanvas.Children.Add(_waveCore[i]);
        }
        DrawWave(2.4);
    }

    private void OnWaveFrame(object? sender, object e)
    {
        if (Visibility != Visibility.Visible || _bootError) return;
        DrawWave((DateTime.UtcNow - _shownAt).TotalSeconds);
    }

    private static (double R, double G, double B) SpectrumColour(double t)
    {
        var wrapped = ((t % 1) + 1) % 1;
        var pos = wrapped * Spectrum.Length;
        var i = (int)Math.Floor(pos) % Spectrum.Length;
        var j = (i + 1) % Spectrum.Length;
        var f = pos - Math.Floor(pos);
        var s = f * f * (3 - 2 * f); // smoothstep, hues melt
        var a = Spectrum[i];
        var b = Spectrum[j];
        return (a.R + (b.R - a.R) * s,
                a.G + (b.G - a.G) * s,
                a.B + (b.B - a.B) * s);
    }

    private void DrawWave(double timeSec)
    {
        var midY = _waveHeight / 2;
        // The whole wave breathes slowly.
        var breathe = 0.82 + 0.18 * Math.Sin(timeSec * 0.32);
        var amp = _waveHeight * 0.38 * breathe;
        var travel = timeSec * 0.026;
        var coreWidth = Math.Max(2, _waveHeight * 0.034);

        double Y(double u)
        {
            var taper = Math.Pow(Math.Sin(u * Math.PI), 0.45);
            return midY +
                Math.Sin(u * Math.PI * 2.1 - timeSec * 0.85) * amp * taper +
                Math.Sin(u * Math.PI * 4.3 - timeSec * 1.3) * amp * 0.20 * taper +
                Math.Sin(u * Math.PI * 7.0 - timeSec * 1.8) * amp * 0.055 * taper;
        }

        for (var i = 0; i < WaveSegments; i++)
        {
            var u0 = i / (double)WaveSegments;
            var u1 = (i + 1) / (double)WaveSegments;
            var u = (u0 + u1) / 2;
            var taper = Math.Pow(Math.Sin(u * Math.PI), 0.45);
            var colour = SpectrumColour(u * 0.85 - travel);

            // Halo pass: same line, wider and faint, ends fading.
            var edgeFade = Math.Pow(Math.Sin(u * Math.PI), 1.4);
            _waveHaloBrush[i].Color = Color.FromArgb(
                (byte)(255 * 0.16 * edgeFade),
                (byte)colour.R, (byte)colour.G, (byte)colour.B);
            _waveHalo[i].X1 = u0 * _waveWidth; _waveHalo[i].Y1 = Y(u0);
            _waveHalo[i].X2 = u1 * _waveWidth; _waveHalo[i].Y2 = Y(u1);

            // Core pass: tapered thickness/alpha, white lift at peak.
            var lift = taper * taper * 0.35;
            _waveCoreBrush[i].Color = Color.FromArgb(
                (byte)(255 * Math.Pow(taper, 1.6)),
                (byte)(colour.R + (255 - colour.R) * lift),
                (byte)(colour.G + (255 - colour.G) * lift),
                (byte)(colour.B + (255 - colour.B) * lift));
            _waveCore[i].StrokeThickness =
                Math.Max(0.05, coreWidth * Math.Pow(taper, 0.8));
            _waveCore[i].X1 = u0 * _waveWidth; _waveCore[i].Y1 = Y(u0);
            // Slight overlap so the core is one smooth stroke.
            _waveCore[i].X2 = u1 * _waveWidth + (u1 - u0) * _waveWidth * 0.6;
            _waveCore[i].Y2 = Y(u1) + (Y(u1) - Y(u0)) * 0.6;
        }
    }
}
