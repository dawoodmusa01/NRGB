# N/RGB — Minimal UI + MSI Mystic Light Safe Mode

App ka naam har jagah **N/RGB** hai: window title, sidebar logo ke saath
naam, installer (`NRGB-Setup.exe`, slash file naam mein nahi chal sakta),
docs. Purana naam kahin istemal nahi hota.

## Layout (Dawood ki photo wala, bilkul waisa hi)
- Gehra dark navy background, left sidebar: triangle logo + N/RGB,
  Home (purple selected), Settings, About. Upar right green dot Running.
- Top bar card: green tick, All Systems OK / RGB Controller Ready,
  Selected Devices (selected / total), Profile Default dropdown.
- Left card Devices: Select All tick, har device icon + generic naam +
  chhoti tafseel (Motherboard/ARGB Header, RAM/DDR5, Keyboard/USB,
  Mouse/USB), purple toggle switch, halat ka text. RGB ON green sirf
  jab asal CONTROL ACTIVE ho; warna blueprint state likhi aati hai
  (DETECTED, SELECTED, UNSUPPORTED, SAFE MODE waghera).
- Right card Lighting Control: effect dropdown (Rainbow, rang wala
  daira), poori rainbow color bar, Brightness slider %, Speed slider %.
- Koi charts, analytics, decorative cards, news ya cloud nahi.
- Sirf asal detected devices dikhte hain; ARGB headers utne hi jitne
  detect hon (1 to 1, 4 to 4). Specific model naam UI par kabhi nahi.
- RAM section mein dikhta hai lekin toggle disabled, test baaki,
  Dawood ke kehne par hi test hoga. Keyboard UNSUPPORTED, mouse write
  test baaki — halat sachhi dikhti hai, RGB ON ka jhoota dawa nahi.

## Device states
DETECTED, SELECTED, CONTROL ACTIVE, DESELECTED,
DEFAULT/FIRMWARE CONTROL, CONFLICT DETECTED, SAFE MODE, UNSUPPORTED,
DISCONNECTED, UNKNOWN OWNERSHIP. CONTROL ACTIVE sirf asal write kamyab
honay par; sirf tick/ownership par SELECTED.

## MSI Mystic Light safe mode
- Sirf MSI Center chal raha hona conflict ka saboot NAHI. Conflict sirf
  verified ownership check, backend status ya exclusive-access error se
  pakka hota hai. Ownership pata na chale to us device ke liye SAFE MODE.
- Asal conflict par: us device ki writes foran band, queued writes
  cancel, ownership release, firmware/default restore koshish
  (Confirmed / Unconfirmed / Unsupported — verified na ho to success
  nahi dikhta), device SAFE MODE — MSI CONFLICT, controls disable,
  baaki devices chalte rahen, diagnostic log likha jata hai.
- Safe mode panel: "SAFE MODE — MSI CONFLICT", "N/RGB control:
  Released", "Hardware status: Ownership conflict", "RGB restoration:
  ...", "Check Again" button.
- Recovery: Check Again par ownership recheck; conflict khatam ho to
  safe mode khatam lekin device deselected hi rehta hai, MSI settings
  overwrite nahi hotin, user khud dobara select karta hai. Khud
  ownership wapas kabhi nahi li jati, reconnect par bhi nahi.
- Kabhi nahi: MSI Center/Mystic Light process band karna, services ya
  startup disable karna, MSI software uninstall/modify karna,
  simultaneous writes, blind SMBus, failed write ki repeated retry,
  ek device ke conflict par poori app band karna. Ye raaste code mein
  hain hi nahi.

## Deselect
Commands band, pending writes cancel, ownership release, firmware/
default restore jahan supported. Deselect ka matlab RGB OFF kabhi nahi.
