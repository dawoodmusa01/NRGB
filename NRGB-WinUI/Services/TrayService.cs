using NrgbWinUI.Models;
using System.Runtime.InteropServices;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;

namespace NrgbWinUI.Services;

/// <summary>
/// System-tray icon for "Minimise to tray". Uses a hidden message-only
/// window for tray callbacks so the main window procedure is never
/// subclassed. Double-click restores; right-click offers Open / Exit.
/// Call <see cref="Initialize"/> once from the main window constructor.
/// </summary>
public static class TrayService
{
    private const uint NimAdd = 0x00000000;
    private const uint NimDelete = 0x00000002;
    private const uint NifMessage = 0x00000001;
    private const uint NifIcon = 0x00000002;
    private const uint NifTip = 0x00000004;
    private const uint TrayCallbackMessage = 0x0400 + 1; // WM_APP + 1
    private const uint WmLButtonDoubleClick = 0x0203;
    private const uint WmRButtonUp = 0x0205;
    private const uint WmNull = 0x0000;
    private const uint ImageIcon = 1;
    private const uint LoadFromFile = 0x00000010;
    private const uint MfString = 0x00000000;
    private const uint TpmRightButton = 0x0002;
    private const uint TpmReturnCmd = 0x0100;
    private static readonly IntPtr HwndMessage = new(-3);

    private static Window? _window;
    private static IntPtr _messageWindow;
    private static IntPtr _icon;
    private static bool _iconOwned;
    private static bool _iconAdded;
    private static WndProcDelegate? _wndProc;

    private delegate IntPtr WndProcDelegate(
        IntPtr window, uint message, IntPtr wParam, IntPtr lParam);

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct WndClassEx
    {
        public uint Size;
        public uint Style;
        public IntPtr WndProc;
        public int ClsExtra;
        public int WndExtra;
        public IntPtr Instance;
        public IntPtr Icon;
        public IntPtr Cursor;
        public IntPtr Background;
        [MarshalAs(UnmanagedType.LPWStr)] public string? MenuName;
        [MarshalAs(UnmanagedType.LPWStr)] public string ClassName;
        public IntPtr IconSmall;
    }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct NotifyIconData
    {
        public uint Size;
        public IntPtr Window;
        public uint Id;
        public uint Flags;
        public uint CallbackMessage;
        public IntPtr Icon;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string Tip;
        public uint State;
        public uint StateMask;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string Info;
        public uint TimeoutOrVersion;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
        public string InfoTitle;
        public uint InfoFlags;
        public Guid ItemGuid;
        public IntPtr BalloonIcon;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct Point
    {
        public int X;
        public int Y;
    }

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern ushort RegisterClassEx(ref WndClassEx windowClass);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr CreateWindowEx(
        uint exStyle, string className, string windowName, uint style,
        int x, int y, int width, int height, IntPtr parent, IntPtr menu,
        IntPtr instance, IntPtr param);

    [DllImport("user32.dll")]
    private static extern IntPtr DefWindowProc(
        IntPtr window, uint message, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    private static extern bool DestroyWindow(IntPtr window);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr GetModuleHandle(string? moduleName);

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    private static extern bool Shell_NotifyIcon(uint message, ref NotifyIconData data);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr LoadImage(
        IntPtr instance, string name, uint type, int width, int height, uint load);

    [DllImport("user32.dll")]
    private static extern IntPtr LoadIcon(IntPtr instance, IntPtr iconName);

    [DllImport("user32.dll")]
    private static extern bool DestroyIcon(IntPtr icon);

    [DllImport("user32.dll")]
    private static extern IntPtr CreatePopupMenu();

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern bool AppendMenu(
        IntPtr menu, uint flags, IntPtr id, string text);

    [DllImport("user32.dll")]
    private static extern int TrackPopupMenu(
        IntPtr menu, uint flags, int x, int y, int reserved,
        IntPtr window, IntPtr rect);

    [DllImport("user32.dll")]
    private static extern bool DestroyMenu(IntPtr menu);

    [DllImport("user32.dll")]
    private static extern bool GetCursorPos(out Point point);

    [DllImport("user32.dll")]
    private static extern bool SetForegroundWindow(IntPtr window);

    [DllImport("user32.dll")]
    private static extern bool PostMessage(
        IntPtr window, uint message, IntPtr wParam, IntPtr lParam);

    /// <summary>True only while the tray icon actually exists.
    /// Minimise-to-tray must check this: hiding the window with
    /// no tray icon would strand the user.</summary>
    public static bool IsAvailable => _iconAdded;

    public static void Initialize(Window window)
    {
        // Idempotent for the same window; after Remove() a fresh
        // Initialize works again (handlers are unsubscribed and
        // state cleared there, so nothing double-subscribes).
        if (_window is not null) return;
        _window = window;

        try
        {
            _messageWindow = CreateMessageWindow();
            if (_messageWindow != IntPtr.Zero)
            {
                _icon = LoadTrayIcon();
                var data = BuildIconData();
                _iconAdded = Shell_NotifyIcon(NimAdd, ref data);
            }
        }
        catch
        {
            // No tray icon is better than a crashed app; minimise then
            // behaves normally because the icon never appeared.
            _iconAdded = false;
        }

        window.AppWindow.Changed += OnAppWindowChanged;
        window.Closed += OnWindowClosed;
    }

    private static void OnWindowClosed(
        object sender, WindowEventArgs args) => Remove();

    /// <summary>Removes the tray icon (also called when the window closes).</summary>
    public static void Remove()
    {
        try
        {
            if (_iconAdded && _messageWindow != IntPtr.Zero)
            {
                var data = BuildIconData();
                Shell_NotifyIcon(NimDelete, ref data);
            }
        }
        catch { /* exiting anyway */ }
        _iconAdded = false;

        // Only an icon loaded from our file is ours to destroy;
        // the shared system fallback icon must never be destroyed.
        if (_icon != IntPtr.Zero && _iconOwned)
            DestroyIcon(_icon);
        _icon = IntPtr.Zero;
        _iconOwned = false;
        if (_messageWindow != IntPtr.Zero)
        {
            DestroyWindow(_messageWindow);
            _messageWindow = IntPtr.Zero;
        }
        // Unsubscribe and clear every reference so a later
        // Initialize starts clean and no handler outlives the
        // window it belonged to.
        if (_window is not null)
        {
            try
            {
                _window.AppWindow.Changed -= OnAppWindowChanged;
                _window.Closed -= OnWindowClosed;
            }
            catch { /* window already gone */ }
            _window = null;
        }
        _wndProc = null;
    }

    private static NotifyIconData BuildIconData() => new()
    {
        Size = (uint)Marshal.SizeOf<NotifyIconData>(),
        Window = _messageWindow,
        Id = 1,
        Flags = NifMessage | NifIcon | NifTip,
        CallbackMessage = TrayCallbackMessage,
        Icon = _icon,
        Tip = "N/RGB v2.6",
        Info = "",
        InfoTitle = ""
    };

    private static IntPtr LoadTrayIcon()
    {
        var iconPath = Path.Combine(
            AppContext.BaseDirectory, "Assets", "icon.ico");
        if (File.Exists(iconPath))
        {
            var loaded = LoadImage(IntPtr.Zero, iconPath, ImageIcon, 16, 16, LoadFromFile);
            if (loaded != IntPtr.Zero)
            {
                _iconOwned = true;
                return loaded;
            }
        }
        // IDI_APPLICATION fallback so the tray entry is never blank.
        _iconOwned = false;
        return LoadIcon(IntPtr.Zero, new IntPtr(32512));
    }

    private static IntPtr CreateMessageWindow()
    {
        _wndProc = OnMessage;
        var instance = GetModuleHandle(null);
        var windowClass = new WndClassEx
        {
            Size = (uint)Marshal.SizeOf<WndClassEx>(),
            WndProc = Marshal.GetFunctionPointerForDelegate(_wndProc),
            Instance = instance,
            ClassName = "NRGBTrayMessageWindow"
        };
        RegisterClassEx(ref windowClass);
        return CreateWindowEx(
            0, windowClass.ClassName, "", 0, 0, 0, 0, 0,
            HwndMessage, IntPtr.Zero, instance, IntPtr.Zero);
    }

    private static IntPtr OnMessage(
        IntPtr window, uint message, IntPtr wParam, IntPtr lParam)
    {
        if (message == TrayCallbackMessage)
        {
            var mouseEvent = (uint)(lParam.ToInt64() & 0xFFFF);
            if (mouseEvent == WmLButtonDoubleClick)
                RestoreWindow();
            else if (mouseEvent == WmRButtonUp)
                ShowMenu();
            return IntPtr.Zero;
        }
        return DefWindowProc(window, message, wParam, lParam);
    }

    private static void OnAppWindowChanged(
        AppWindow sender, AppWindowChangedEventArgs args)
    {
        if (!args.DidPresenterChange) return;
        if (!SettingsStore.Current.MinimiseToTray) return;
        if (sender.Presenter is OverlappedPresenter presenter &&
            presenter.State == OverlappedPresenterState.Minimized)
        {
            if (!IsAvailable)
            {
                // Never silently hide when the user would have no way to restore.
                presenter.Restore();
                App.State.Banner = new BannerMessage(
                    "System tray icon unavailable",
                    "The window was kept visible because the system tray icon could not be created, so hiding it would leave no way to restore it.",
                    Retry: false);
                AppController.Notify();
                return;
            }
            sender.Hide();
        }
    }

    public static void RestoreWindow()
    {
        if (_window is null) return;
        _window.AppWindow.Show();
        if (_window.AppWindow.Presenter is OverlappedPresenter presenter &&
            presenter.State == OverlappedPresenterState.Minimized)
        {
            presenter.Restore();
        }
        _window.Activate();
        SetForegroundWindow(
            WinRT.Interop.WindowNative.GetWindowHandle(_window));
    }

    private static void ShowMenu()
    {
        var menu = CreatePopupMenu();
        if (menu == IntPtr.Zero) return;
        try
        {
            AppendMenu(menu, MfString, new IntPtr(1), "Open");
            AppendMenu(menu, MfString, new IntPtr(2), "Exit");
            GetCursorPos(out var point);
            SetForegroundWindow(_messageWindow);
            var choice = TrackPopupMenu(
                menu, TpmReturnCmd | TpmRightButton,
                point.X, point.Y, 0, _messageWindow, IntPtr.Zero);
            PostMessage(_messageWindow, WmNull, IntPtr.Zero, IntPtr.Zero);

            if (choice == 1)
                RestoreWindow();
            else if (choice == 2)
            {
                Remove();
                _window?.Close();
            }
        }
        finally
        {
            DestroyMenu(menu);
        }
    }
}
