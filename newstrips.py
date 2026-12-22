"""Frames around drains the C++ engine reported that nobody has checked yet: out/ns0.jpg, out/ns1.jpg"""
import re,cv2,numpy as np,os
L=[("b_papa_ppo19c",39.53),("new_pint17_6",32.42),("new_pint17_6",58.65),("new_pint17_7",128.78),("new_xclash",44.33),("new_xmain_b",78.57),("nyc_monaco_60",48.23),("winter_classics_60",39.8),("nyc2023_60",24.7),("nyc2023_60",61.0)]
R=[]
for n,t in L:
    d="data_blind" if n[:2]=="b_" else "data_new" if n[:4]=="new_" else "data"; c=cv2.VideoCapture(f"{d}/{n}.mkv")
    A=np.array([[float(a),float(b),float(l)] for a,b,l in re.findall(r"arm ([\d.]+) ([\d.]+) L([\d.]+)",open(f"out/c4/{n}.txt").read())]); A=A[np.argsort(-A[:,1])][:2]; cx,cy=A[:,0].mean(),A[:,1].mean(); w=max(abs(A[0,0]-A[1,0])*1.25,A[:,2].max()*3); q=[]
    for k in(-1.5,-1.0,-.7,-.5,-.35,-.2,-.1,0,.15,.4,1.5,3):
        c.set(cv2.CAP_PROP_POS_MSEC,max(0,t+k)*1000); ok,f=c.read()
        if not ok: q.append(np.zeros((190,210,3),np.uint8)); continue
        h0,w0=f.shape[:2]; s=min(1920/w0,1080/h0); f=cv2.resize(f,(int(w0*s),int(h0*s))); f=cv2.copyMakeBorder(f,0,1080-f.shape[0],0,1920-f.shape[1],cv2.BORDER_CONSTANT)
        x0,x1=int(max(0,cx-w)),int(min(1920,cx+w)); y0,y1=int(max(0,cy-w*1.1)),int(min(1080,cy+w*.7)); g=cv2.resize(f[y0:y1,x0:x1],(210,190)); cv2.putText(g,f"{k:+.2f}",(4,16),0,.5,(0,255,0),1); q.append(g)
    r=np.hstack(q); cv2.putText(r,f"{n} {t}",(4,184),0,.55,(0,255,255),2); R.append(r)
for i in(0,1): cv2.imwrite(f"out/ns{i}.jpg",np.vstack(R[i*5:i*5+5]))
