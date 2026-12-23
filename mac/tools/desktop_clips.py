"""Pack full-length native room and portrait animations for the desktop client."""
from pathlib import Path
import struct, subprocess, sys, zlib
from fractions import Fraction

raw, out = map(Path, sys.argv[1:])
out.mkdir(exist_ok=True, parents=True)
def pack(name, entries):
    target = out / (name + '.fig')
    if target.exists() and target.stat().st_mtime >= max(p.stat().st_mtime for p in [Path(__file__), *entries.values()]):
        return
    header = bytearray(struct.pack('<8sI', b'OBFIG001', len(entries)))
    data = bytearray()
    for key, path in entries.items():
        w, h, rate = subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0','-show_entries','stream=width,height,r_frame_rate','-of','csv=p=0',path],text=True).strip().split(',')
        w,h = int(w),int(h)
        args = ['ffmpeg','-v','error','-i',path,'-an']
        if key.startswith('m'):
            args += ['-vf','format=rgba,colorkey=black:0.01:0']
        frames = subprocess.check_output(args+['-pix_fmt','rgba','-f','rawvideo','-'])
        size = w*h*4
        assert frames and len(frames)%size == 0
        header.extend(struct.pack('<32sIIII',key.encode(),w,h,len(frames)//size,round(Fraction(rate))))
        for i in range(0,len(frames),size):
            block = zlib.compress(frames[i:i+size], 2)
            data.extend(struct.pack('<I',len(block)))
            data.extend(block)
    target.write_bytes(header+data)

for race,names in [('t',['proj','proloop','start']),('p',['ring','glow']),('z',['start',None,'drip'])]:
    entries = {f'm{i}':raw/f'glue_ready{race}_{n}.smk' for i,n in enumerate(names) if n}
    if all(p.exists() for p in entries.values()):
        pack('room-'+race,entries)
for idle in raw.glob('portrait-*-idle.smk'):
    pid = idle.stem.split('-')[1]
    entries = {}
    for mode in ('idle','talk'):
        for p in [raw/f'portrait-{pid}-{mode}.smk',*sorted((out.parent/'variants').glob(f'portrait-{pid}-{mode}?.smk'))]:
            if p.exists():
                entries[f'p{pid}_'+p.stem.split('-')[-1]]=p
    pack('face-'+pid,entries)
