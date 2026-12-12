// N/RGB — pehla Windows test EXE (Win32, Qt ke baghair).
// Dawood ke layout ki bunyaad: sidebar, top status, Devices toggles,
// Lighting Control. Sachhai: RGB ON sirf asal control par; is test
// version mein hardware par rang bhejna band hai (test baaki), RAM /
// Keyboard / Mouse apni asal halat par disabled hain.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <string>

static HFONT g_font, g_fontBold, g_fontTitle;
static HWND g_status;

static HWND label(HWND p, const char* t, int x, int y, int w, int h, HFONT f) {
    HWND c = CreateWindowA("STATIC", t, WS_CHILD | WS_VISIBLE, x, y, w, h, p,
                           nullptr, GetModuleHandleA(nullptr), nullptr);
    SendMessageA(c, WM_SETFONT, (WPARAM)f, TRUE);
    return c;
}
static HWND check(HWND p, const char* t, int x, int y, int w, BOOL on, BOOL en, int id) {
    HWND c = CreateWindowA("BUTTON", t, WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                           x, y, w, 26, p, (HMENU)(INT_PTR)id,
                           GetModuleHandleA(nullptr), nullptr);
    SendMessageA(c, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageA(c, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    EnableWindow(c, en);
    return c;
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_font = CreateFontA(17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                             0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fontBold = CreateFontA(18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        g_fontTitle = CreateFontA(28, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                  0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        label(h, "N/RGB", 24, 18, 150, 36, g_fontTitle);
        label(h, "Home", 24, 90, 120, 26, g_fontBold);
        label(h, "Settings", 24, 126, 120, 26, g_font);
        label(h, "About", 24, 162, 120, 26, g_font);
        label(h, "All Systems OK   |   Selected Devices: 2 / 5   |   Profile: Default",
              190, 24, 640, 28, g_fontBold);
        label(h, "Devices", 190, 80, 200, 28, g_fontBold);
        check(h, "Motherboard  (test baaki)", 190, 118, 300, TRUE, TRUE, 101);
        check(h, "ARGB Header  (detect light ke baad)", 190, 152, 340, TRUE, TRUE, 102);
        check(h, "RAM  (Dawood ke kehne par test)", 190, 186, 340, FALSE, FALSE, 103);
        check(h, "Keyboard  (abhi support nahi)", 190, 220, 340, FALSE, FALSE, 104);
        check(h, "Mouse  (test baaki)", 190, 254, 300, FALSE, FALSE, 105);
        label(h, "Lighting Control", 560, 80, 240, 28, g_fontBold);
        label(h, "Effect: Rainbow", 560, 118, 240, 26, g_font);
        label(h, "Brightness: 100%", 560, 152, 240, 26, g_font);
        label(h, "Speed: 50%", 560, 186, 240, 26, g_font);
        HWND b = CreateWindowA("BUTTON", "Apply", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                               560, 228, 140, 36, h, (HMENU)201,
                               GetModuleHandleA(nullptr), nullptr);
        SendMessageA(b, WM_SETFONT, (WPARAM)g_fontBold, TRUE);
        g_status = label(h, "Ye pehla test EXE hai. Hardware rang test PC par hoga.",
                         190, 320, 640, 28, g_font);
        label(h, "Copyright (C) 2026 Dawood Musa", 24, 356, 400, 24, g_fontBold);
        label(h, "Licensed under GPL-3.0. Credit Dawood Musa; modified versions must "
                 "stay open under GPL-3.0. See LICENSE file. No warranty.",
              24, 382, 830, 24, g_font);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == 201)
            SetWindowTextA(g_status,
                "Test baaki hai: asal rang PC par confirm karke on hoga.");
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE, LPSTR, int show) {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    WNDCLASSA wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.lpszClassName = "NRGBWindow";
    wc.hbrBackground = CreateSolidBrush(RGB(7, 11, 30));
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    RegisterClassA(&wc);
    HWND h = CreateWindowA("NRGBWindow", "N/RGB", WS_OVERLAPPEDWINDOW,
                           CW_USEDEFAULT, CW_USEDEFAULT, 900, 470,
                           nullptr, nullptr, hi, nullptr);
    ShowWindow(h, show);
    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
