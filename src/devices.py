"""Device drivers for N/RGB v1.

- Motherboard + fans: ASUS AURA USB HID controller (0B05:19AF), 65-byte
  reports, report ID 0xEC. Hardware effects only; writes happen only when
  the user presses Apply. No polling, no background traffic.
- Mouse: Glorious Model O (258A:0036) Sinowealth config read + backup.
  Writing is implemented but kept disabled in v1 until tested with Dawood
  present, because it writes the mouse EEPROM.
- Keyboard Bloody MS68: not supported yet (protocol undocumented).
- RAM: UI mein tick dikhta hai lekin disabled hai. Dawood ke kehne par
  test bilkul nahi karna jab tak wo khud na kahe — RAM/SMBus par koi
  likhai nahi, koi PawnIO install nahi, koi admin service nahi.
"""
import hidwin

AURA_VID, AURA_PID = 0x0B05, 0x19AF
MOUSE_VID, MOUSE_PID = 0x258A, 0x0036
KEYBOARD_VID, KEYBOARD_PID = 0x1956, 0xBA11

# AURA hardware effect modes (controller ke apne modes, software streaming
# nahi — is liye background mein koi polling/CPU nahi lagta).
# "tested" sirf wohi hai jo asal device par verify ho chuka ho; baaki UI
# mein "test baaki" ke saath dikhte hain, light aane ke baad ek ek karke
# Dawood ke saamne test honge, jo glitch kare wo hata diya jayega.
# Reactive / Temperature jaise effects hardware mode nahi hain, un ke liye
# lagataar software streaming + polling chahiye jo low-resource waday ke
# khilaf hai, is liye v1 mein shamil nahi.
EFFECTS = {
    "off":               {"mode": 0x00, "label": "Off",               "color": False, "tested": False},
    "static":            {"mode": 0x01, "label": "Static",            "color": True,  "tested": False},
    "breathing":         {"mode": 0x02, "label": "Breathing",         "color": True,  "tested": False},
    "flashing":          {"mode": 0x03, "label": "Flashing",          "color": True,  "tested": False},
    "spectrum_cycle":    {"mode": 0x04, "label": "Spectrum Cycle",    "color": False, "tested": False},
    "rainbow":           {"mode": 0x05, "label": "Rainbow",           "color": False, "tested": False},
    "spectrum_breathing": {"mode": 0x06, "label": "Spectrum Breathing", "color": False, "tested": False},
    "chase_fade":        {"mode": 0x07, "label": "Chase Fade",        "color": True,  "tested": False},
    "spectrum_chase_fade": {"mode": 0x08, "label": "Spectrum Chase Fade", "color": False, "tested": False},
    "chase":             {"mode": 0x09, "label": "Chase",             "color": True,  "tested": False},
    "spectrum_chase":    {"mode": 0x0A, "label": "Spectrum Chase",    "color": False, "tested": False},
    "spectrum_wave":     {"mode": 0x0B, "label": "Wave (Spectrum)",   "color": False, "tested": False},
    "chase_rainbow":     {"mode": 0x0C, "label": "Chase Rainbow Pulse", "color": False, "tested": False},
    "random_flicker":    {"mode": 0x0D, "label": "Random Flicker",    "color": False, "tested": False},
    "music":             {"mode": 0x0E, "label": "Music",             "color": False, "tested": False},
}


def _pkt(*b):
    return bytes(b) + bytes(65 - len(b))


def scale(rgb, brightness_pct):
    f = max(0, min(100, brightness_pct)) / 100.0
    return tuple(int(round(c * f)) for c in rgb)


class Aura:
    """ASUS AURA motherboard controller: onboard LEDs + har ARGB header alag.

    Channel pehchan:
      "onboard"  -> motherboard ki apni RGB
      "argb1".."argbN" -> har ARGB header alag channel (protocol mein
      0-indexed, UI mein 1-indexed naam).
    Asal channel ginati controller ki config table se probe() mein parhi
    jati hai; light aane ke baad PC par probe chala kar ginati pakki hogi.
    Us se pehle fallback 3 headers dikhte hain, sab par "test baaki".
    """

    FALLBACK_ARGB_CHANNELS = 3

    def __init__(self):
        self.dev = hidwin.find(AURA_VID, AURA_PID, usage_page=0xFF72)
        self.firmware = None
        self.argb_channels = self.FALLBACK_ARGB_CHANNELS
        self.mainboard_leds = 3
        self.discovered = False  # probe se asal ginati mili ya nahi
        self.config_table = None  # raw config table, light ke baad jaanch ke liye

    @property
    def present(self):
        return self.dev is not None

    def probe(self):
        """Read firmware string + config table. Read-only.

        Config table se ARGB channel ginati parhta hai taake UI mein utne
        hi headers dikhen jitne asal mein hain. Light aane ke baad PC par
        ye chala kar ginati pakki karni hai.
        """
        if not self.present:
            return False
        with self.dev:
            self.dev.write(_pkt(0xEC, 0x82))
            resp = self._read_resp(0x02)
            if resp:
                self.firmware = resp[2:18].split(b"\x00")[0].decode("ascii", "replace")
            self.dev.write(_pkt(0xEC, 0xB0))
            resp = self._read_resp(0x30)
            if resp:
                table = resp[4:64]
                self.config_table = bytes(table)
                if 1 <= table[0x02] <= 4:
                    self.argb_channels = table[0x02]
                    self.discovered = True
                # table[0x1C] held mainboard LED count on the test board
                # (TUF B850M-E, firmware AULA3-AR32-0309); fall back to 3.
                if 1 <= table[0x1C] <= 16:
                    self.mainboard_leds = table[0x1C]
        return True

    def channels(self):
        """UI ke liye channel list: onboard + har ARGB header alag.

        Har channel: {"key", "label", "note"}. Ginati probe se pakki na
        ho to fallback headers dikhte hain aur note mein "test baaki"
        rehta hai; probe ke baad bhi har header ka rang test Dawood ke
        saamne hona baaki hai, is liye label waisa hi rehta hai jab tak
        asal test pass na ho.
        """
        status = self.detect_status()
        chans = [{"key": "onboard", "label": "Motherboard onboard RGB",
                  "note": "test baaki", "status": status["onboard"]}]
        for i in range(1, self.argb_channels + 1):
            key = f"argb{i}"
            chans.append({"key": key,
                          "label": f"ARGB Header {i} (fans)",
                          "note": "test baaki", "status": status[key]})
        return chans

    def detect_status(self):
        """Auto-detect halat, sirf jo asal mein parha ja sake.

        - Onboard: config table mein mainboard LED ginati mile to
          "laga hua hai (N LEDs)", warna "pata nahi chal saka".
        - ARGB headers: controller sirf headers ki ginati batata hai,
          kis header mein fan/strip laga hai ye electrically detect
          nahi hota (ARGB data line ek-tarfa hai). Is liye har header
          par saaf "detect nahi ho saka" — andaza nahi lagaya jata.
          Light aane ke baad ek ek header ka rang badal kar Dawood
          khud confirm karega kis mein kuch laga hai.
        - Controller hi na mile to sab "pata nahi chal saka".
        """
        if not self.present:
            keys = ["onboard"] + [f"argb{i}" for i in range(1, self.argb_channels + 1)]
            return {k: "pata nahi chal saka (controller nahi mila)" for k in keys}
        if self.discovered and self.mainboard_leds > 0:
            onboard = f"laga hua hai ({self.mainboard_leds} LEDs)"
        else:
            onboard = "pata nahi chal saka"
        status = {"onboard": onboard}
        for i in range(1, self.argb_channels + 1):
            status[f"argb{i}"] = "detect nahi ho saka"
        return status

    @staticmethod
    def channel_index(key):
        """'argb1' -> protocol channel 0; 'onboard' -> None."""
        if key.startswith("argb"):
            return int(key[4:]) - 1
        return None

    def _read_resp(self, marker):
        for _ in range(5):
            resp = self.dev.read(65, 1000)
            if resp is None:
                return None
            if len(resp) > 2 and resp[0] == 0xEC and resp[1] == marker:
                return resp
        return None

    def apply_channels(self, selected, effect: str, rgb, brightness: int):
        """Sirf selected channels par effect lagao.

        selected: channel keys ka set/list, masalan {"onboard", "argb2"}.
        Jo header select nahi, usay bilkul nahi chheda jata.
        """
        if not self.present:
            raise OSError("AURA controller nahi mila")
        spec = EFFECTS[effect]
        mode = spec["mode"]
        r, g, b = scale(rgb, brightness)
        selected = set(selected)
        with self.dev:
            for key in sorted(selected):
                ch = self.channel_index(key)
                if ch is not None and 0 <= ch < self.argb_channels:
                    self.dev.write(_pkt(0xEC, 0x3B, ch, 0x00, mode, r, g, b))
            if "onboard" in selected:
                self.dev.write(_pkt(0xEC, 0x35, 0x04, 0x00, 0x00, mode))
                if spec["color"]:
                    mask = (1 << self.mainboard_leds) - 1
                    colors = []
                    for _ in range(self.mainboard_leds):
                        colors += [r, g, b]
                    self.dev.write(_pkt(0xEC, 0x36, mask >> 8, mask & 0xFF, 0x00, *colors))
            self.dev.write(_pkt(0xEC, 0x3F, 0x55))

    def apply(self, motherboard: bool, fans: bool, effect: str, rgb, brightness: int):
        """Purana tareeqa (compat): motherboard=onboard, fans=saare headers."""
        selected = set()
        if motherboard:
            selected.add("onboard")
        if fans:
            selected.update(f"argb{i}" for i in range(1, self.argb_channels + 1))
        self.apply_channels(selected, effect, rgb, brightness)

    def restore_default(self):
        """Back to Aura default rainbow on onboard + saare ARGB headers."""
        self.apply(True, True, "rainbow", (0, 0, 0), 100)


class GloriousMouse:
    """Glorious Model O (Sinowealth). Read/backup in v1; write gated off."""

    WRITE_ENABLED = False  # v1: Dawood ke saamne test ke baad on hoga

    def __init__(self):
        self.ctrl = None
        self.data = None
        for d in hidwin.enumerate_devices(MOUSE_VID, MOUSE_PID):
            if d.feat_len >= 520:
                self.data = d
            elif d.feat_len >= 6:
                self.ctrl = d

    @property
    def present(self):
        return self.ctrl is not None and self.data is not None

    def read_config(self) -> bytes:
        """Read the 520-byte config feature report (131 bytes used)."""
        if not self.present:
            raise OSError("Mouse nahi mila")
        with self.ctrl, self.data:
            self.ctrl.set_feature(bytes([0x05, 0x11, 0, 0, 0, 0]))
            return self.data.get_feature(0x04, 520)

    def describe(self, cfg: bytes) -> str:
        return (f"effect={cfg[53]} brightness_byte=0x{cfg[56]:02X} "
                f"color R{cfg[57]} G{cfg[59]} B{cfg[58]}")


def keyboard_present() -> bool:
    return hidwin.find(KEYBOARD_VID, KEYBOARD_PID) is not None
