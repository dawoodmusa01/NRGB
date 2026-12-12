"""Read-only probe: AURA firmware/config + Glorious mouse config. No writes to LEDs."""
import sys
import hidwin

def hexs(b):
    return " ".join(f"{x:02X}" for x in b)

print("== AURA interfaces 0B05:19AF ==")
for d in hidwin.enumerate_devices(0x0B05, 0x19AF):
    print(d, d.path)

aura = hidwin.find(0x0B05, 0x19AF, usage_page=0xFF72) or hidwin.find(0x0B05, 0x19AF, min_out=65)
print("chosen aura:", aura)
if aura:
    with aura:
        for cmd, name in ((0x82, "firmware"), (0xB0, "config")):
            pkt = bytes([0xEC, cmd]) + bytes(63)
            aura.write(pkt)
            for _ in range(5):
                resp = aura.read(65, 1000)
                if resp is None:
                    print(name, "no response")
                    break
                print(name, "resp:", hexs(resp[:20]), "...")
                if len(resp) > 2 and resp[0] == 0xEC:
                    if cmd == 0x82:
                        print("  firmware string:", resp[2:18])
                    else:
                        table = resp[4:64]
                        print("  config table:", hexs(table))
                        print(f"  argb_channels={table[0x02]} mainboard_leds={table[0x1B]} rgb_headers={table[0x1D]}")
                    break

print("== Mouse interfaces 258A:0036 ==")
for d in hidwin.enumerate_devices(0x258A, 0x0036):
    print(d, d.path)

# Sinowealth: report 5 selects config page, report 4 is 520-byte feature config
ctrl = None
data = None
for d in hidwin.enumerate_devices(0x258A, 0x0036):
    if d.feat_len >= 520:
        data = d
    elif d.feat_len >= 6:
        ctrl = d
print("mouse ctrl:", ctrl)
print("mouse data:", data)
if ctrl and data:
    with ctrl, data:
        ctrl.set_feature(bytes([0x05, 0x11, 0, 0, 0, 0]))
        cfg = data.get_feature(0x04, 520)
        print("mouse config len:", len(cfg))
        print("first 64:", hexs(cfg[:64]))
        print("bytes 48..72:", hexs(cfg[48:72]))
        print(f"effect[53]={cfg[53]} brightness[56]={cfg[56]:#04x} "
              f"R[57]={cfg[57]} B[58]={cfg[58]} G[59]={cfg[59]} off[130]={cfg[130]}")
        print("nonzero tail beyond 131:", any(cfg[131:]))
print("PROBE OK")
