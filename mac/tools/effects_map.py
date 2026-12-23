"""Generate the desktop HD Effects showcase as a standalone UMS scenario."""
from pathlib import Path
from struct import pack
from random import Random

def chunk(tag, data=b''):
    return tag.encode('ascii') + pack('<I', len(data)) + data

def scenario():
    title = b'HD Effects\0'
    description = b'Visual sandbox. Watch the depot burn down. Toggle HD Effects in Graphics to compare.\0'
    data = chunk('VER ',pack('<H',205)) + chunk('DIM ',pack('<HH',32,32))
    data += chunk('ERA ',bytes(2)) + chunk('OWNR',bytes([6]+[0]*10+[7]))
    data += chunk('SIDE',bytes([1]*12)) + chunk('STR ',pack('<3H',2,6,6+len(title))+title+description)
    data += chunk('SPRP',pack('<HH',1,2)) + chunk('FORC',bytes(20)) + chunk('VCOD')
    rng = Random(82)
    tiles = bytearray()
    for y in range(32):
        for x in range(0,32,2):
            # Two inlets with mirrored rocky banks. The eastern one is volcanic.
            bank = 18 + min(abs(x-14),abs(x-16))//-2 + 3
            group = (126 if x<16 else 132) if y==bank else (6 if y>bank else 2)
            v = rng.randrange(3)
            tiles.extend(pack('<HH',group*16+v,(group+1)*16+v))
    data += chunk('MTXM',tiles) + chunk('THG2') + chunk('MASK',bytes(1024))
    units = bytearray()
    def unit(kind,x,y,hp=100,owner=0):
        units.extend(pack('<I6H4BI2H2I',len(units)//36+1,x,y,kind,0,0,18,owner,hp,100,100,1500,0,0,0,0))
    unit(214,512,512)
    unit(113,320,432)  # Factory
    unit(156,448,448)  # Pylon
    unit(160,544,432)  # Gateway
    unit(131,736,432)  # Hatchery
    unit(109,512,592,3)  # Low HP for a real destruction event
    for i in range(3):
        unit(176+i,320+i*64,528,owner=11)
    unit(0,512,512)
    data += chunk('UNIT',units)
    for name,n,k in [('UNIx',4168,228),('UPGx',794,61),('TECx',396,44)]:
        data += chunk(name,bytes([1])*k+bytes(n-k))
    data += chunk('PUNI',bytes([1])*5700)+chunk('PUPx',bytes(2318))+chunk('PTEx',bytes(1672))
    return data+chunk('UPRP',bytes(1280))+chunk('MRGN',bytes(5100))+chunk('TRIG')+chunk('COLR',bytes(range(8)))

if __name__=='__main__':
    (Path(__file__).resolve().parents[1]/'art'/'HD-Effects.chk').write_bytes(scenario())
