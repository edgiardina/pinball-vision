import pickle,cv2,numpy as np,sys
from flippers import R
n=sys.argv[1];S=pickle.load(open(f"out/{n}.states.pkl","rb"));rows=[]
for a in S[:8]:
    r=[]
    for k in("u","v"):
        im=np.zeros((2*R,2*R),np.uint8);im[a["mask"]]=np.clip(a[k],0,255);r.append(cv2.resize(im,(200,200)))
    g=np.full((200,900),30,np.uint8);s=np.clip(a["s"][600:2400],-2,2)
    pts=np.stack([np.arange(len(s))/2,100-s*45],1).astype(np.int32);cv2.polylines(g,[pts],False,255,1);cv2.putText(g,f"{a['px']:.0f},{a['py']:.0f}",(5,20),0,.6,200,1);rows.append(np.hstack(r+[g]))
cv2.imwrite(f"out/{n}.peek.jpg",np.vstack(rows))
c=cv2.VideoCapture(f"data/{n}.mkv");L=[]
for i in range(2400):
    ok,f=c.read()
    if i%300==0:L.append(f[800:960,900:1240])
cv2.imwrite(f"out/{n}.raw.jpg",np.vstack([np.hstack(L[:4]),np.hstack(L[4:8])]))
