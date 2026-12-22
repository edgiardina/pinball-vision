"""Frame strips for drains that haven't been checked by eye yet. Reads clips only."""
import re,cv2,pickle,numpy as np
from concurrent.futures import ThreadPoolExecutor
from labels import path
cv2.setNumThreads(1); SEEN={("asteroid_35",32.9),("asteroid_60",62.8),("dolly",136.6),("globetrotters_35",26.8),("globetrotters_35",44.4),("globetrotters_35",78.0),("new_nepl3",24.8),("new_nepl3",88.5),("new_nepl3",131.9),("new_nycq_satin",122.7),("new_nycq_satin",159.0),("new_pint17_1",118.8),("new_pint17_3",.8),("new_pint17_3",136.7),("new_pint17_4",56.5),("new_pint17_5",29.4),("new_pint17_5",104.3),("new_pint17_5",130.9),("new_pint17_6",80.4),("new_pint17_7",110.1),("new_x2023_b",77.1),("new_xclash",76.0),("new_xclassics",78.0),("paragon_35",39.8),("paragon_60",69.6),("sinbad",17.0),("sinbad",77.5),("sinbad",136.0),("silverball_35",10.7),("transformers",103.1),("nyc2023_60",61.0),("nyc2023_60",81.9)}
J=[];tot=0
for l in open("out/d3/log"):
    m=re.match(r"(\S+) tracks",l)
    if not m: continue
    for t,s in re.findall(r"\((?:np\.float64\()?([\d.]+)\)?, '([^']+)'",l):
        tot+=1
        if (m[1],float(t)) not in SEEN: J.append((m[1],float(t),s,pickle.load(open(f"out/d3/{m[1]}.pkl","rb"))["box"]))
J.sort();print(tot,"drains,",len(J),"to check")
def row(j):
    n,t,s,(x0,y0,w,h)=j;c=cv2.VideoCapture(path(n));a=max(0,t-1.4);c.set(0,a*1000);fps=c.get(5);F=[];nx=0
    for i in range(int(2.3*fps)):
        ok,f=c.read()
        if not ok:break
        if i>=nx: nx+=.2*fps;q=cv2.resize(cv2.convertScaleAbs(cv2.resize(f,(1920,1080))[y0:y0+h,x0:x0+w],alpha=1.3,beta=12),(165,140));cv2.putText(q,f"{a+i/fps-t:+.1f}",(3,136),0,.4,(0,255,255),1);F.append(q)
    F=(F+[np.zeros((140,165,3),np.uint8)]*11)[:11];r=np.hstack(F)
    for c_,k in (((0,0,0),4),((0,255,0),1)): cv2.putText(r,f"{n} {t} {s}",(4,14),0,.5,c_,k)
    return r
with ThreadPoolExecutor(6) as ex:R=list(ex.map(row,J))
for k in range(0,len(R),14): cv2.imwrite(f"out/d3/s{k//14}.jpg",np.vstack(R[k:k+14]))
