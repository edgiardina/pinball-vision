"""Show every frame at 30 fps around the flippers for a stretch of video, with the engine's flip calls marked, so flips can be hand-counted.
python flipsheet.py CLIP START SECONDS RESULTS_DIR"""
import sys,re,subprocess,cv2,numpy as np
n,a,d,O=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]),sys.argv[4]
T=open(f"{O}/{n}.txt").read(); A=[(float(x),float(y),float(L)) for x,y,L in re.findall(r"arm (\d+) (\d+) L(\d+)",T)]; E=[(float(t),s) for t,s in re.findall(r"flip ([\d.]+) (\w+)",T)]
L=max(q[2] for q in A); ym=max(q[1] for q in A); A=[q for q in A if q[1]>ym-2.5*L]; x0=int(max(0,min(q[0] for q in A)-.3*L)); x1=int(max(q[0] for q in A)+.3*L); y0=int(max(0,min(q[1] for q in A)-.9*L)); y1=int(min(1080,ym+1.0*L)); w,h=(x1-x0)//2*2,(y1-y0)//2*2
p={"b":"data_blind","n":"data_new"}.get(n[0] if n.startswith(("b_","new_")) else "","data"); W=92; H=int(h*W/w)//2*2
b=subprocess.run(["ffmpeg","-v","error","-ss",str(a),"-t",str(d),"-i",f"{p}/{n}.mkv","-vf",f"fps=30,scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:0:0,crop={w}:{h}:{x0}:{y0},scale={W}:{H}","-f","rawvideo","-pix_fmt","bgr24","-"],stdout=subprocess.PIPE).stdout
F=np.frombuffer(b,np.uint8).reshape(-1,H,W,3).copy(); C=20; R=[]
for i,f in enumerate(F):
    f=cv2.convertScaleAbs(f,alpha=1.3,beta=10); t=a+i/30
    for e,s in E:
        if t<=e<t+1/30: cv2.rectangle(f,(0,0) if s=="left" else (W//2,0),(W//2-1,H-1) if s=="left" else (W-1,H-1),(0,255,0),2)
    if i%C==0: cv2.putText(f,f"{t:.1f}",(1,10),0,.35,(0,255,255),1)
    R.append(f)
while len(R)%C: R.append(R[0]*0)
cv2.imwrite(f"out/fs_{n}.jpg",np.vstack([np.hstack(R[i:i+C]) for i in range(0,len(R),C)])); print(n,"calls",[e for e in E if a<=e[0]<a+d])
