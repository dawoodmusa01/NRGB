"""Safe AURA test: fans+mainboard static red for 3s, then restore rainbow."""
import time
import hidwin

def pkt(*b):
    return bytes(b) + bytes(65 - len(b))

aura = hidwin.find(0x0B05, 0x19AF, usage_page=0xFF72)
assert aura, "AURA not found"
with aura:
    # ARGB headers 0..2 static red (0x3B: channel, 0, mode=1 static, R,G,B)
    for ch in range(3):
        print("argb static red ch", ch, aura.write(pkt(0xEC, 0x3B, ch, 0x00, 0x01, 255, 0, 0)))
    # Mainboard: effect static (0x35 ch=4 mode=1), color via 0x36 mask 0x0007 (3 LEDs)
    print("mb effect", aura.write(pkt(0xEC, 0x35, 0x04, 0x00, 0x00, 0x01)))
    print("mb color", aura.write(pkt(0xEC, 0x36, 0x00, 0x07, 0x00,
                                     255, 0, 0, 255, 0, 0, 255, 0, 0)))
    print("commit", aura.write(pkt(0xEC, 0x3F, 0x55)))
    time.sleep(3)
    # Restore rainbow everywhere (Aura default)
    for ch in range(3):
        print("argb rainbow ch", ch, aura.write(pkt(0xEC, 0x3B, ch, 0x00, 0x05, 0, 0, 0)))
    print("mb rainbow", aura.write(pkt(0xEC, 0x35, 0x04, 0x00, 0x00, 0x05)))
    print("commit2", aura.write(pkt(0xEC, 0x3F, 0x55)))
print("AURA TEST OK")
