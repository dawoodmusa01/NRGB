using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media.Imaging;

namespace NrgbWinUI.Controls;

// Shared logo everywhere, rendered from the exact standalone Rust
// renderer in Source/logo-render (resvg 0.44 SVG 520x230) (compiled and rendered to the
// transparent Assets/nrgb-logo.png / nrgb-wordmark.png assets).
public sealed partial class LogoWordmark : UserControl
{
    public static readonly DependencyProperty LogoFontSizeProperty =
        DependencyProperty.Register(nameof(LogoFontSize), typeof(double), typeof(LogoWordmark),
            new PropertyMetadata(36.0, (d, _) => ((LogoWordmark)d).Apply()));

    public static readonly DependencyProperty ShowTaglineProperty =
        DependencyProperty.Register(nameof(ShowTagline), typeof(bool), typeof(LogoWordmark),
            new PropertyMetadata(true, (d, _) => ((LogoWordmark)d).Apply()));

    public double LogoFontSize
    {
        get => (double)GetValue(LogoFontSizeProperty);
        set => SetValue(LogoFontSizeProperty, value);
    }

    public bool ShowTagline
    {
        get => (bool)GetValue(ShowTaglineProperty);
        set => SetValue(ShowTaglineProperty, value);
    }

    private string? _appliedKey;

    public LogoWordmark()
    {
        InitializeComponent();
        // Re-decode once the real rasterization scale is known and
        // whenever it changes (monitor move / DPI change), so the
        // bitmap always matches the pixels it occupies on screen.
        Loaded += (_, _) => Apply();
        Apply();
    }

    private void Apply()
    {
        // Sharpness (Dawood 2026-12-17): the old fractional height
        // (e.g. 18 * 1.08 = 19.44px) plus a full-size bitmap scaled
        // down by composition softened the logo. Snap the display
        // height to whole pixels and decode the PNG at exactly the
        // pixel size it will occupy (display height x rasterization
        // scale), so no resampling blur is introduced.
        var height = Math.Max(1, Math.Round(
            ShowTagline ? LogoFontSize * 1.30 : LogoFontSize * 1.08));
        LogoImage.Height = height;
        var scale = XamlRoot?.RasterizationScale ?? 1.0;
        var decodeHeight = Math.Max(1, (int)Math.Round(height * scale));
        var uri = ShowTagline
            ? "ms-appx:///Assets/nrgb-logo.png"
            : "ms-appx:///Assets/nrgb-wordmark.png";
        var key = uri + "@" + decodeHeight;
        if (key == _appliedKey) return;
        _appliedKey = key;
        LogoImage.Source = new BitmapImage(new Uri(uri))
        {
            DecodePixelHeight = decodeHeight,
        };
    }
}
