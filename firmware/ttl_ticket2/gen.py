# Split the ticket into ink-only segments: blank rows -> ESC J feed, empty side bytes cropped (GS L margin).
import sys; sys.path.insert(0,'../../tools')
import ticket
from prn import rows
img=ticket.ticket('../../assets/cards/00_fool.jpg','0','ШУТ','прямое положение',
 'Начало пути, лёгкость и доверие к миру. Время шагнуть в неизвестное без лишних раздумий.',
 'скажи «да» тому, что давно откладываешь.')
R=rows(img); H=len(R); WB=len(R[0])
blank=[not any(r) for r in R]
segs=[]; y=0; feed=0
while y<H:
    if blank[y]: feed+=1; y+=1; continue
    y0=y
    while y<H and not (all(blank[y:y+3]) if y+3<=H else blank[y]): y+=1   # run ends at >=3 blank rows
    run=R[y0:y]
    cols=[b for b in range(WB) if any(r[b] for r in run)]
    x0,x1=cols[0],cols[-1]+1
    data=b''.join(r[x0:x1] for r in run)
    segs.append((feed,x0,x1-x0,len(run),data)); feed=0
total=sum(len(s[4]) for s in segs)
print(f'full {H*WB} B -> {total} B in {len(segs)} segments, est {total*10/9600:.1f}s')
with open('ticket2.h','w') as o:
    o.write('#pragma once\nstruct Seg{uint8_t feed,x,wb; uint16_t h; uint32_t off;};\n')
    off=0; blob=b''; lst=[]
    for f,x,wb,h,d in segs: lst.append(f'{{{f},{x},{wb},{h},{off}}}'); off+=len(d); blob+=d
    o.write(f'const Seg SEGS[]={{{",".join(lst)}}};\nconst uint16_t NSEG={len(segs)};\n')
    o.write('const uint8_t BLOB[] PROGMEM={'+','.join(map(str,blob))+'};\n')
