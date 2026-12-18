using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using NrgbWinUI.Models;
using NrgbWinUI.Services;
using NrgbWinUI.Views;

namespace NrgbWinUI;

public partial class App : Application
{
    public static AppState State { get; } = new();
    public static NeuroEngineService Engine { get; } = new();
    private Window? _window;

    public App()
    {
        // Startup checkpoints: first real Windows run crashed with
        // 0xC0000374 and no window/log; these local-only entries
        // (plus UnhandledException) make the failing stage visible
        // in %LOCALAPPDATA%\NRGB-WinUI\logs\diagnostics.log.
        UnhandledException += (_, e) =>
        {
            DiagnosticsLog.Write(LogSeverity.Error, "startup",
                $"UnhandledException: {e.Exception}");
            DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
        };
        DiagnosticsLog.Write(LogSeverity.Info, "startup",
            "App constructor entered.");
        InitializeComponent();
        DiagnosticsLog.Write(LogSeverity.Info, "startup",
            "App InitializeComponent done.");
        DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
    }

    public static void ApplyToggleOutline(ToggleSwitch toggle)
    {
        var queue = new Queue<DependencyObject>();
        queue.Enqueue(toggle);
        while (queue.Count > 0)
        {
            var node = queue.Dequeue();
            if (node is Border border &&
                (border.Name == "SwitchOuter" ||
                 border.CornerRadius.TopLeft >= 8))
            {
                border.BorderThickness = new Thickness(2);
                border.BorderBrush = new SolidColorBrush(Colors.White);
                if (border.Name == "SwitchOuter") return;
            }
            if (node is Microsoft.UI.Xaml.Shapes.Rectangle rect &&
                rect.ActualWidth >= 36 && rect.ActualHeight >= 16 &&
                rect.ActualHeight <= 24)
            {
                rect.Stroke = new SolidColorBrush(Colors.White);
                rect.StrokeThickness = 2;
            }
            for (var i = 0; i < VisualTreeHelper.GetChildrenCount(node); i++)
                queue.Enqueue(VisualTreeHelper.GetChild(node, i));
        }
    }

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        DiagnosticsLog.Write(LogSeverity.Info, "startup",
            "OnLaunched entered.");
        if (!SingleInstance.TryAcquire(() =>
            {
                var window = _window;
                if (window is null) return;
                window.DispatcherQueue.TryEnqueue(TrayService.RestoreWindow);
            }))
        {
            DiagnosticsLog.Write(LogSeverity.Info, "startup",
                "Second instance detected; activation signalled, exiting.");
            DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
            Exit();
            return;
        }
        _ = DiagnosticsLog.FlushAsync();
        _window = new MainWindow();
        DiagnosticsLog.Write(LogSeverity.Info, "startup",
            "MainWindow constructed.");
        DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
        _window.Activate();
        DiagnosticsLog.Write(LogSeverity.Info, "startup",
            "MainWindow activated.");
        DiagnosticsLog.FlushAsync().GetAwaiter().GetResult();
        // Startup entry passes --minimised (Settings copy promises
        // minimised boot); minimise via the presenter, never hide
        // to tray unless the user enabled that separately.
        if (Environment.GetCommandLineArgs().Contains("--minimised") &&
            _window.AppWindow.Presenter is
                Microsoft.UI.Windowing.OverlappedPresenter presenter)
            presenter.Minimize();
        if (_window.Content is Grid root)
        {
            var splash = new LoadingScreen();
            splash.BootFinished += () => root.Children.Remove(splash);
            Grid.SetRowSpan(splash, 2);
            Canvas.SetZIndex(splash, 10);
            root.Children.Add(splash);
        }
    }
}
