"""N/RGB v1 — halka phulka ARGB control, Dawood ke PC ke liye.

Ek hi file teen kaam karti hai:
  NRGB-Setup.exe        -> installer window (per-user install, admin nahi)
  NRGB.exe              -> app (tray icon ke saath)
  NRGB.exe --uninstall  -> Settings se uninstall
  NRGB.exe --selftest   -> detection/probe report, koi rang change nahi

Design: koi polling nahi, device ko sirf Apply par likha jata hai,
ek hi instance chalta hai, kisi aur app se takraav nahi.
"""
import ctypes
import json
import os
import shutil
import subprocess
import sys
import threading

APP_NAME = "N/RGB"
APP_ID = "NRGB"
VERSION = "1.0.0"
INSTALL_DIR = os.path.join(os.environ.get("LOCALAPPDATA", ""), "Programs", APP_ID)
SETTINGS_DIR = os.path.join(os.environ.get("APPDATA", ""), APP_ID)
SETTINGS_FILE = os.path.join(SETTINGS_DIR, "settings.json")
EXE_NAME = APP_ID + ".exe"


# ---------------------------------------------------------------- settings
def load_settings():
    try:
        with open(SETTINGS_FILE, encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return {"channels": {"onboard": True, "argb1": True, "argb2": True,
                             "argb3": True},
                "effect": "static", "color": "#FF0000", "brightness": 100,
                "autostart": False, "minimize_to_tray": False}


def save_settings(s):
    os.makedirs(SETTINGS_DIR, exist_ok=True)
    with open(SETTINGS_FILE, "w", encoding="utf-8") as f:
        json.dump(s, f, indent=2)


def hex_to_rgb(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


# ---------------------------------------------------------------- selftest
def selftest():
    import devices
    print(f"{APP_NAME} {VERSION} selftest")
    aura = devices.Aura()
    print("AURA present:", aura.present)
    if aura.present:
        aura.probe()
        print("firmware:", aura.firmware)
        print("argb_channels:", aura.argb_channels, "mainboard_leds:", aura.mainboard_leds)
        print("discovered:", aura.discovered)
        if aura.config_table:
            print("config_table:", aura.config_table.hex(" "))
    for ch in aura.channels():
        print(f"channel {ch['key']}: {ch['label']} — {ch['status']} ({ch['note']})")
    mouse = devices.GloriousMouse()
    print("Mouse present:", mouse.present,
          "— laga hua hai" if mouse.present else "— kuch nahi laga")
    if mouse.present:
        cfg = mouse.read_config()
        print("mouse config:", mouse.describe(cfg), "len:", len(cfg))
    kb = devices.keyboard_present()
    print("Keyboard present:", kb, "— laga hua hai" if kb else "— kuch nahi laga")
    print("RAM: detect nahi ho saka (test baaki, Dawood ke kehne par)")
    # apni RAM nap kar batao
    try:
        import ctypes.wintypes as wt

        class PMC(ctypes.Structure):
            _fields_ = [("cb", wt.DWORD), ("PageFaultCount", wt.DWORD),
                        ("PeakWorkingSetSize", ctypes.c_size_t),
                        ("WorkingSetSize", ctypes.c_size_t),
                        ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                        ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                        ("PagefileUsage", ctypes.c_size_t),
                        ("PeakPagefileUsage", ctypes.c_size_t)]

        pmc = PMC()
        pmc.cb = ctypes.sizeof(pmc)
        ctypes.WinDLL("psapi").GetProcessMemoryInfo(
            ctypes.WinDLL("kernel32").GetCurrentProcess(), ctypes.byref(pmc), pmc.cb)
        print(f"RAM working set: {pmc.WorkingSetSize / 1048576:.1f} MB")
    except Exception as e:
        print("RAM measure failed:", e)
    print("SELFTEST OK")
    return 0


# ---------------------------------------------------------------- install
def _shortcut(target, link_path, desc):
    ps = ("$s=(New-Object -ComObject WScript.Shell).CreateShortcut('%s');"
          "$s.TargetPath='%s';$s.Description='%s';$s.Save()" % (link_path, target, desc))
    subprocess.run(["powershell", "-NoProfile", "-WindowStyle", "Hidden", "-Command", ps],
                   creationflags=0x08000000, timeout=30)


def _start_menu_link():
    return os.path.join(os.environ.get("APPDATA", ""), "Microsoft", "Windows",
                        "Start Menu", "Programs", APP_NAME + ".lnk")


def _startup_link():
    return os.path.join(os.environ.get("APPDATA", ""), "Microsoft", "Windows",
                        "Start Menu", "Programs", "Startup", APP_NAME + ".lnk")


def do_install():
    import winreg
    os.makedirs(INSTALL_DIR, exist_ok=True)
    dest = os.path.join(INSTALL_DIR, EXE_NAME)
    src = os.path.abspath(sys.argv[0])
    if os.path.normcase(src) != os.path.normcase(dest):
        shutil.copy2(src, dest)
    _shortcut(dest, _start_menu_link(), APP_NAME)
    key = winreg.CreateKey(winreg.HKEY_CURRENT_USER,
                           r"Software\Microsoft\Windows\CurrentVersion\Uninstall" + "\\" + APP_ID)
    size_kb = os.path.getsize(dest) // 1024
    for name, val in [("DisplayName", APP_NAME), ("DisplayVersion", VERSION),
                      ("Publisher", "Noor"), ("InstallLocation", INSTALL_DIR),
                      ("DisplayIcon", dest),
                      ("UninstallString", f'"{dest}" --uninstall'),
                      ("NoModify", 1), ("NoRepair", 1)]:
        if isinstance(val, int):
            winreg.SetValueEx(key, name, 0, winreg.REG_DWORD, val)
        else:
            winreg.SetValueEx(key, name, 0, winreg.REG_SZ, val)
    winreg.SetValueEx(key, "EstimatedSize", 0, winreg.REG_DWORD, size_kb)
    winreg.CloseKey(key)
    return dest


def do_uninstall():
    import winreg
    for link in (_start_menu_link(), _startup_link()):
        try:
            os.remove(link)
        except OSError:
            pass
    try:
        winreg.DeleteKey(winreg.HKEY_CURRENT_USER,
                         r"Software\Microsoft\Windows\CurrentVersion\Uninstall" + "\\" + APP_ID)
    except OSError:
        pass
    # chalti hui exe khud delete nahi hoti; temp se safai wala process chala do
    bat = os.path.join(os.environ.get("TEMP", ""), "noor-argb-uninstall.bat")
    with open(bat, "w") as f:
        f.write("@echo off\r\nping 127.0.0.1 -n 3 >nul\r\n"
                f'rmdir /s /q "{INSTALL_DIR}"\r\n'
                f'rmdir /s /q "{SETTINGS_DIR}"\r\n'
                'del "%~f0"\r\n')
    subprocess.Popen(["cmd", "/c", bat], creationflags=0x08000000)
    return 0


def is_installed_copy():
    return os.path.normcase(os.path.abspath(sys.argv[0])) == \
        os.path.normcase(os.path.join(INSTALL_DIR, EXE_NAME))


# ---------------------------------------------------------------- GUI
def run_gui(installer_mode=False):
    import tkinter as tk
    from tkinter import colorchooser, messagebox
    import devices

    # ek hi instance
    mutex = ctypes.WinDLL("kernel32").CreateMutexW(None, False, "NRGB-single")
    if ctypes.get_last_error() == 183:  # ERROR_ALREADY_EXISTS
        root = tk.Tk(); root.withdraw()
        messagebox.showinfo(APP_NAME, "N/RGB pehle se chal raha hai, tray icon dekho.")
        return 0

    s = load_settings()
    aura = devices.Aura()
    mouse = devices.GloriousMouse()
    kb = devices.keyboard_present()

    root = tk.Tk()
    root.title(APP_NAME + (" Setup" if installer_mode else ""))
    root.geometry("430x760")
    root.resizable(False, False)
    root.configure(bg="#1b1b22")

    fg, bg, accent = "#f2f2f5", "#1b1b22", "#e84393"
    style = {"bg": bg, "fg": fg, "font": ("Segoe UI", 11)}

    tk.Label(root, text="N/RGB", font=("Segoe UI", 20, "bold"),
             bg=bg, fg=accent).pack(pady=(14, 2))
    tk.Label(root, text="Halka ARGB control — motherboard, ARGB headers, fans",
             bg=bg, fg="#9a9aa5", font=("Segoe UI", 9)).pack()

    if installer_mode:
        tk.Label(root, text="Install karne se app tumhare account mein lagegi,\n"
                            "admin password nahi chahiye. Settings se uninstall\n"
                            "bhi ho jayegi.",
                 justify="center", **style).pack(pady=16)
        status = tk.Label(root, text="", bg=bg, fg="#7ee787", font=("Segoe UI", 10))
        status.pack()

        def install_click():
            try:
                dest = do_install()
                status.config(text="Install ho gaya. App khul raha hai...")
                subprocess.Popen([dest], creationflags=0x08000000)
                root.after(1200, root.destroy)
            except Exception as e:
                messagebox.showerror(APP_NAME, f"Install nahi hua: {e}")

        tk.Button(root, text="Install karo", command=install_click, bg=accent, fg="white",
                  font=("Segoe UI", 12, "bold"), relief="flat", padx=24, pady=8).pack(pady=10)
        root.mainloop()
        return 0

    # --- device tick list: onboard + har ARGB header alag ---
    # Channel ginati controller se parho (read-only probe). Light band ho
    # ya controller na mile to fallback headers "test baaki" ke saath.
    if aura.present:
        try:
            aura.probe()
        except Exception:
            pass
    tk.Label(root, text="Devices — jis par tick, sirf usi ka rang badlega",
             **style).pack(anchor="w", padx=20, pady=(16, 6))
    saved_channels = s.get("channels")
    if not isinstance(saved_channels, dict):
        # purani settings (motherboard/fans) se migrate karo
        saved_channels = {"onboard": bool(s.get("motherboard", True))}
        for i in range(1, aura.argb_channels + 1):
            saved_channels[f"argb{i}"] = bool(s.get("fans", True))
    vars_ = {}
    rows = []
    for ch in aura.channels():
        rows.append((ch["key"], ch["label"], aura.present,
                     f"{ch['status']}, {ch['note']}"))
    rows += [
        ("mouse", "Mouse (Glorious Model O)", False,
         ("laga hua hai" if mouse.present else "kuch nahi laga") + ", test baaki hai"),
        ("keyboard", "Keyboard (Bloody MS68)", False,
         ("laga hua hai" if kb else "kuch nahi laga") + ", abhi support nahi"),
        ("ram", "RAM (G.Skill Trident Z5 Neo)", False,
         "detect nahi ho saka, test baaki, Dawood ke kehne par"),
    ]
    for key, label, enabled, note in rows:
        v = tk.BooleanVar(value=bool(saved_channels.get(key, False)) and enabled)
        vars_[key] = v
        text = label + (f"  —  {note}" if note else "")
        tk.Checkbutton(root, text=text, variable=v, state="normal" if enabled else "disabled",
                       bg=bg, fg=fg, selectcolor="#2c2c38", activebackground=bg,
                       activeforeground=fg, font=("Segoe UI", 10),
                       disabledforeground="#6a6a75").pack(anchor="w", padx=28)
    tk.Label(root, text="ARGB header mein kuch laga hai ya nahi, controller\n"
                        "ye nahi bata sakta — is liye \"detect nahi ho saka\"\n"
                        "likha hai. Rang badal kar khud confirm hoga.",
             bg=bg, fg="#9a9aa5", font=("Segoe UI", 9), justify="left"
             ).pack(anchor="w", padx=20, pady=(4, 0))

    # --- rang ---
    color_var = tk.StringVar(value=s.get("color", "#FF0000"))
    tk.Label(root, text="Rang", **style).pack(anchor="w", padx=20, pady=(14, 4))
    row = tk.Frame(root, bg=bg); row.pack(anchor="w", padx=20)
    swatch = tk.Label(row, width=4, height=1, bg=color_var.get(), relief="solid", bd=1)
    swatch.pack(side="left")

    def pick_color():
        c = colorchooser.askcolor(color_var.get(), title="Rang chuno")
        if c and c[1]:
            color_var.set(c[1].upper())
            swatch.config(bg=color_var.get())

    tk.Button(row, text="Rang chuno", command=pick_color, bg="#2c2c38", fg=fg,
              relief="flat", padx=12, pady=4).pack(side="left", padx=8)
    for preset in ("#FF0000", "#00FF00", "#0000FF", "#FF00FF", "#00FFFF", "#FFA500", "#FFFFFF"):
        tk.Button(row, bg=preset, width=2, relief="flat",
                  command=lambda p=preset: (color_var.set(p), swatch.config(bg=p))
                  ).pack(side="left", padx=2)

    # --- brightness ---
    tk.Label(root, text="Brightness", **style).pack(anchor="w", padx=20, pady=(12, 0))
    bright = tk.Scale(root, from_=5, to=100, orient="horizontal", length=340,
                      bg=bg, fg=fg, troughcolor="#2c2c38", highlightthickness=0)
    bright.set(s.get("brightness", 100))
    bright.pack(padx=20)

    # --- effect ---
    tk.Label(root, text="Effect", **style).pack(anchor="w", padx=20, pady=(10, 4))
    effect_var = tk.StringVar(value=s.get("effect", "static"))
    if effect_var.get() not in devices.EFFECTS:
        effect_var.set("static")
    label_to_key = {}
    labels = []
    for key, spec in devices.EFFECTS.items():
        label = spec["label"] + ("" if spec["tested"] else "  (test baaki)")
        label_to_key[label] = key
        labels.append(label)
    effect_label = tk.StringVar(
        value=[l for l, k in label_to_key.items() if k == effect_var.get()][0])

    def on_effect(label):
        effect_var.set(label_to_key[label])

    menu = tk.OptionMenu(root, effect_label, *labels, command=on_effect)
    menu.config(bg="#2c2c38", fg=fg, activebackground="#3a3a48",
                activeforeground=fg, relief="flat", font=("Segoe UI", 11),
                highlightthickness=0, width=30)
    menu["menu"].config(bg="#2c2c38", fg=fg, activebackground=accent,
                        font=("Segoe UI", 11))
    menu.pack(anchor="w", padx=20)
    tk.Label(root, text="\"test baaki\" wale effects light aane ke baad\n"
                        "ek ek karke tumhare saamne test honge.",
             bg=bg, fg="#9a9aa5", font=("Segoe UI", 9), justify="left"
             ).pack(anchor="w", padx=20, pady=(4, 0))

    # Startup/tray OPTIONAL hai (Dawood ka order): default OFF,
    # sirf tick karne par on hota hai.
    autostart = tk.BooleanVar(value=bool(s.get("autostart", False)))
    tk.Checkbutton(root, text="Windows ke saath chalao (optional)",
                   variable=autostart, bg=bg, fg=fg, selectcolor="#2c2c38",
                   activebackground=bg, activeforeground=fg,
                   font=("Segoe UI", 10)).pack(anchor="w", padx=20, pady=(12, 0))
    minimize_to_tray = tk.BooleanVar(
        value=bool(s.get("minimize_to_tray", False)))
    tk.Checkbutton(root, text="Band karne par tray mein jao (optional)",
                   variable=minimize_to_tray, bg=bg, fg=fg,
                   selectcolor="#2c2c38", activebackground=bg,
                   activeforeground=fg,
                   font=("Segoe UI", 10)).pack(anchor="w", padx=20)

    status = tk.Label(root, text="", bg=bg, fg="#7ee787", font=("Segoe UI", 10),
                      wraplength=360)
    status.pack(pady=8)

    def selected_channels():
        return {ch["key"] for ch in aura.channels() if vars_[ch["key"]].get()}

    def persist():
        save_settings({"channels": {k: vars_[k].get() for k in vars_
                                    if k == "onboard" or k.startswith("argb")},
                       "effect": effect_var.get(), "color": color_var.get(),
                       "brightness": int(bright.get()),
                       "autostart": autostart.get(),
                       "minimize_to_tray": minimize_to_tray.get()})
        link = _startup_link()
        try:
            if autostart.get():
                _shortcut(os.path.abspath(sys.argv[0]), link, APP_NAME)
            elif os.path.exists(link):
                os.remove(link)
        except Exception:
            pass

    def apply_click():
        selected = selected_channels()
        if not selected:
            status.config(text="Pehle kisi device/header par tick lagao.", fg="#ffb86b")
            return
        try:
            aura.apply_channels(selected, effect_var.get(),
                                hex_to_rgb(color_var.get()), int(bright.get()))
            persist()
            status.config(text="Lag gaya. Rang badal gaya hoga, dekho.", fg="#7ee787")
        except Exception as e:
            status.config(text=f"Nahi laga: {e}", fg="#ff7b72")

    def restore_click():
        try:
            aura.restore_default()
            status.config(text="Default rainbow wapas lag gaya.", fg="#7ee787")
        except Exception as e:
            status.config(text=f"Nahi laga: {e}", fg="#ff7b72")

    brow = tk.Frame(root, bg=bg); brow.pack(pady=6)
    tk.Button(brow, text="Apply", command=apply_click, bg=accent, fg="white",
              font=("Segoe UI", 12, "bold"), relief="flat", padx=28, pady=8).pack(side="left", padx=6)
    tk.Button(brow, text="Default wapas", command=restore_click, bg="#2c2c38", fg=fg,
              relief="flat", padx=16, pady=8).pack(side="left", padx=6)

    # --- tray ---
    tray = {"icon": None}

    def setup_tray():
        try:
            import pystray
            from PIL import Image, ImageDraw
            img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
            d = ImageDraw.Draw(img)
            for i, c in enumerate([(255, 0, 0), (255, 165, 0), (255, 255, 0),
                                   (0, 255, 0), (0, 0, 255), (255, 0, 255)]):
                d.pieslice([4, 4, 60, 60], i * 60, (i + 1) * 60, fill=c + (255,))
            d.ellipse([22, 22, 42, 42], fill=(27, 27, 34, 255))

            def show(icon=None, item=None):
                root.after(0, root.deiconify)

            def restore(icon=None, item=None):
                try:
                    aura.restore_default()
                except Exception:
                    pass

            def quit_app(icon=None, item=None):
                if tray["icon"]:
                    tray["icon"].stop()
                root.after(0, root.destroy)

            menu = pystray.Menu(
                pystray.MenuItem("N/RGB kholo", show, default=True),
                pystray.MenuItem("Default rainbow wapas", restore),
                pystray.MenuItem("Band karo", quit_app))
            tray["icon"] = pystray.Icon(APP_ID, img, APP_NAME, menu)
            threading.Thread(target=tray["icon"].run, daemon=True).start()
        except Exception:
            tray["icon"] = None

    setup_tray()

    def on_close():
        # Sirf user tick kare to tray mein jaye; warna asal band.
        if minimize_to_tray.get() and tray["icon"]:
            root.withdraw()
        else:
            if tray["icon"]:
                tray["icon"].stop()
            root.destroy()

    root.protocol("WM_DELETE_WINDOW", on_close)
    if "--tray" in sys.argv and tray["icon"]:
        root.withdraw()
    root.mainloop()
    return 0


def main():
    if "--selftest" in sys.argv:
        return selftest()
    if "--uninstall" in sys.argv:
        return do_uninstall()
    if "--install" in sys.argv:
        do_install()
        print("installed:", INSTALL_DIR)
        return 0
    # Setup file se chalaya gaya aur installed copy nahi hai -> installer dikhao
    installer_mode = not is_installed_copy() and "--tray" not in sys.argv
    return run_gui(installer_mode=installer_mode)


if __name__ == "__main__":
    sys.exit(main())
