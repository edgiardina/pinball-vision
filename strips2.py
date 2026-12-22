import cv2,pickle,sys,numpy as np
from concurrent.futures import ThreadPoolExecutor
cv2.setNumThreads(1);src=lambda n:f"{'data_blind' if n.startswith('b_') else 'data_new' if n.startswith('new_') else 'data'}/{n}.mkv"
J=pickle.load(open("out/d4new.pk","rb"));print(len(J))
def row(j):
    n,t,s=j;Z=pickle.load(open(f"out/d4/{n}.pkl","rb"));L=Z["L"];(lp,lt,_),(rp,rt,_)=Z["pair"];x0,x1=int(max(0,lp[0]-1.7*L)),int(min(1920,rp[0]+1.7*L));y0,y1=int(max(0,lp[1]-2.2*L)),int(min(1080,lt[1]+1.6*L));c=cv2.VideoCapture(src(n));a=max(0,t-1.1);c.set(0,a*1000);fps=c.get(5);F=[];nx=0;B={}
    for q in Z["D"]:B.setdefault(q[0],[]).append(q)
    for i in range(int(1.7*fps)):
        ok,f=c.read()
        if not ok:break
        if i>=nx:
            nx+=.16*fps;f=cv2.resize(f,(1920,1080));T=a+i/fps
            for q in B.get(int(round(T*60)),[]):cv2.circle(f,(int(q[1]),int(q[2])),int(.32*L),(0,255,0),2)
            q=cv2.resize(cv2.convertScaleAbs(f[y0:y1,x0:x1],alpha=1.35,beta=12),(185,150));cv2.putText(q,f"{T-t:+.1f}",(3,146),0,.4,(0,255,255),1);F.append(q)
    r=np.hstack((F+[np.zeros((150,185,3),np.uint8)]*10)[:10])
    for c_,k in(((0,0,0),4),((0,255,0),1)):cv2.putText(r,f"{n} {t} {s}",(4,14),0,.5,c_,k)
    return r
with ThreadPoolExecutor(6) as ex:R=list(ex.map(row,J))
for k in range(0,len(R),13):cv2.imwrite(f"out/n{k//13}.jpg",np.vstack(R[k:k+13]))
