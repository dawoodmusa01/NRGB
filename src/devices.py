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
    "direct":            {"mode": 0xFF, "label": "Direct",            "color": True,  "tested": False},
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
        self.dev = hidwin.find(AURA_VID, AURA_PID, usage_page=0xFF72, usage=0x00A1)
        self.firmware = None
        self.argb_channels = self.FALLBACK_ARGB_CHANNELS
        self.mainboard_leds = 0
        self.rgb_headers = 0
        self.header_max_leds = []  # row byte 0: ceiling per header
        self.header_configured_leds = []  # row byte 1: configured count
        self.header_led_counts = {}  # resize values set by the user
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
                # Identity must be certain before any lighting write.
                if table[0x00] != 0x1E or table[0x01] != 0x9F:
                    return False
                if 1 <= table[0x02] <= 4:
                    self.argb_channels = table[0x02]
                    self.discovered = True
                # Byte 0x02 = ARGB headers, byte 0x03 = 12V RGB
                # headers, byte 0x1B = board's own fixed lights (0 is
                # real on boards with none). Per-header rows follow
                # the first row, e.g. 78 3C 00 01 00 00 on the B850:
                # row byte 0 = ceiling/max (0x78 = 120), row byte 1 =
                # count currently configured on the controller
                # (0x3C = 60). Byte 0 is NOT the configured count.
                # Implausible values stay 0 (unknown), never guessed.
                if table[0x03] <= 4:
                    self.rgb_headers = table[0x03]
                if table[0x1B] <= 16:
                    self.mainboard_leds = table[0x1B]
                self.header_max_leds = []
                self.header_configured_leds = []
                for i in range(self.argb_channels):
                    row = 6 + i * 6
                    max_leds = table[row] if table[row] >= 1 else 0
                    configured = table[row + 1] if (
                        table[row + 1] >= 1
                        and (max_leds == 0 or table[row + 1] <= max_leds)
                    ) else 0
                    self.header_max_leds.append(max_leds)
                    self.header_configured_leds.append(configured)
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

    def _effect_channel(self, key):
        # Effect mode is per channel type: fixed/onboard = 0,
        # addressable headers together = 1 (0 only when the board
        # has no fixed lights or RGB header). The individual header
        # is chosen by the EC36 mask bit, not by this channel.
        if key == "onboard":
            return 0
        return 1 if (self.mainboard_leds > 0 or self.rgb_headers > 0) else 0

    def set_header_led_count(self, key, count):
        # Resize is a user setting saved in the app. It changes
        # direct/streaming frame length only; firmware-effect length
        # comes from the controller config, and no verified packet
        # exists to push a new count to the controller, so none is
        # invented here.
        i = int(key[4:]) if key.startswith("argb") and key[4:].isdigit() else 0
        ceiling = (self.header_max_leds[i - 1]
                   if 1 <= i <= len(self.header_max_leds)
                   and self.header_max_leds[i - 1] > 0 else 120)
        if not (1 <= i <= self.argb_channels and 1 <= count <= ceiling):
            return False
        self.header_led_counts[key] = count
        return True

    def header_led_count(self, key):
        # User resize wins; before any resize, mirror the count
        # configured on the controller, then the header ceiling.
        if key in self.header_led_counts:
            return self.header_led_counts[key]
        i = int(key[4:]) if key.startswith("argb") and key[4:].isdigit() else 0
        if 1 <= i <= len(self.header_configured_leds) \
                and self.header_configured_leds[i - 1] > 0:
            return self.header_configured_leds[i - 1]
        if 1 <= i <= len(self.header_max_leds) \
                and self.header_max_leds[i - 1] > 0:
            return self.header_max_leds[i - 1]
        return 120

    @staticmethod
    def _direct_channel(key):
        return 4 if key == "onboard" else int(key[4:]) - 1

    def _write_direct(self, key, rgb):
        # EC40 frames of 20 LEDs. Byte 2 = direct channel | apply
        # bit 0x10 (1<<4) on the last packet only; byte 3 = start
        # LED, byte 4 = count in this packet. Direct mode itself is
        # selected once per channel type by apply_channels before
        # frames are streamed.
        leds = max(1, self.mainboard_leds) if key == "onboard" \
            else self.header_led_count(key)
        channel = self._direct_channel(key)
        for offset in range(0, leds, 20):
            count = min(20, leds - offset)
            last = offset + count >= leds
            flags = channel | (0x10 if last else 0)
            data = list(rgb) * count
            self.dev.write(_pkt(0xEC, 0x40, flags, offset, count, *data))

    def apply_channels(self, selected, effect: str, rgb, brightness: int):
        """Sirf selected channels par effect lagao.

        selected: channel keys ka set/list, masalan {"onboard", "argb2"}.
        Jo header select nahi, usay bilkul nahi chheda jata. Static
        rang firmware effect se jata hai; direct sirf per-LED
        streaming ke liye hai aur wahi ruk jata hai jo bheja jaye.
        """
        if not self.present:
            raise OSError("AURA controller nahi mila")
        if not self.discovered:
            raise OSError("ARGB headers detect nahi hue; command nahi bheja gaya")
        spec = EFFECTS[effect]
        mode = spec["mode"]
        color = scale(rgb, brightness)
        ordered = [f"argb{i}" for i in range(1, self.argb_channels + 1)
                   if f"argb{i}" in selected]
        if "onboard" in selected:
            ordered.append("onboard")
        if len(ordered) != len(set(selected)):
            raise OSError("channel pehchan pakki nahi; command nahi bheja gaya")
        with self.dev:
            if effect == "direct":
                for ch in sorted({self._effect_channel(k) for k in ordered}):
                    self.dev.write(_pkt(0xEC, 0x35, ch, 0, 0, 0xFF))
                for key in ordered:
                    self._write_direct(key, color)
                return
            # Firmware effects, static included: EC35 mode per channel
            # type, plus EC36 colour in each selected header's own
            # mask slot ONLY when the mode supports colour.
            # Colourless modes (rainbow/spectrum/...) get no EC36.
            # EC3F 0x55 is never sent here: it preserves state in
            # board memory across power-off (flash wear), it is not
            # an apply/commit step -- save_to_board() is the explicit
            # API for it. Brightness scaled the colour above; speed
            # has no verified byte and is not sent blind.
            for ch in sorted({self._effect_channel(k) for k in ordered}):
                self.dev.write(_pkt(0xEC, 0x35, ch, 0, 0, mode))
            if not spec["color"]:
                return
            header_mask = 0
            for key in ordered:
                if key != "onboard":
                    header_mask |= 1 << (int(key[4:]) - 1)
            if header_mask:
                data = [0] * 60
                for bit in range(16):
                    if header_mask & (1 << bit):
                        data[bit * 3:bit * 3 + 3] = color
                self.dev.write(_pkt(0xEC, 0x36, header_mask >> 8,
                                    header_mask & 0xFF, 0, *data))
            if "onboard" in ordered:
                fixed = max(1, self.mainboard_leds)
                mask = (1 << fixed) - 1
                self.dev.write(_pkt(0xEC, 0x36, mask >> 8, mask & 0xFF,
                                    0, *(list(color) * fixed)))

    def apply(self, motherboard: bool, fans: bool, effect: str, rgb, brightness: int):
        """Purana tareeqa (compat): motherboard=onboard, fans=saare headers."""
        selected = set()
        if motherboard:
            selected.add("onboard")
        if fans:
            selected.update(f"argb{i}" for i in range(1, self.argb_channels + 1))
        self.apply_channels(selected, effect, rgb, brightness)

    def restore_default(self):
        """Back to Aura default rainbow on onboard + saare ARGB headers.

        EC35 per channel type only: rainbow is colourless, so no
        EC36, and restore never sends the EC3F board-memory save.
        """
        self.apply(True, True, "rainbow", (0, 0, 0), 100)

    def save_to_board(self):
        """Explicit user action only: EC3F 0x55.

        Preserves the current lighting state in board memory so it
        survives power-off. Ordinary apply/restore never send this,
        because writing board memory on every apply wears the flash.
        """
        if not self.present:
            raise OSError("AURA controller was not found")
        if not self.discovered:
            raise OSError("Motherboard controller was not identified; "
                          "nothing was saved")
        with self.dev:
            self.dev.write(_pkt(0xEC, 0x3F, 0x55))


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
