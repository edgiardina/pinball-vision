"""Pictures of every hit that isn't on a hand mark. python t2_false.py TAG thr OUT.jpg"""
import sys,pickle,subprocess,cv2,numpy as np
tag,th=sys.argv[1],float(sys.argv[2]);F={**pickle.load(open("out/t2/mark/frames.pk","rb")),**pickle.load(open("out/t2/mark/frames_tna.pk","rb"))};M={}
for l in open("out/t2/marks.txt"):
    n,f,*p=l.split();M[n,int(f)]=[(q[0]=="?",*map(float,q.strip("?").split(","))) for q in p]
S=[]
for n,(box,fr) in F.items():
    Z=pickle.load(open(f"out/t2/z/{n}.{tag}.pkl","rb"));R=.35*Z["L"]*400/box[2];w={}
    for q in Z["D"]:
        if q[3]>=th and int(q[0]) in set(fr):
            x,y=(q[1]-box[0])*400/box[2],(q[2]-box[1])*400/box[3]
            if not any(np.hypot(x-a,y-b)<(2 if u else 1.6)*R for u,a,b in M.get((n,int(q[0])),[])):w.setdefault(int(q[0]),[]).append(q)
    if not w:continue
    p=subprocess.Popen(["ffmpeg","-v","quiet","-hwaccel","cuda","-i",f"D:/pinball-vision-training/test/{n}.mkv","-vf",f"fps=60,scale=1920:1080,crop=700:500:{min(box[0]-60,1220)}:580","-f","rawvideo","-pix_fmt","bgr24","-"],stdout=subprocess.PIPE,bufsize=10**7);P={}
    for i in range(max(w)+4):
        b=p.stdout.read(1050000)
        if len(b)<1050000:break
        if any(abs(i-f)<4 for f in w):P[i]=np.frombuffer(b,np.uint8).reshape(500,700,3)
    p.stdout.close();p.kill();X=min(box[0]-60,1220)
    for f,Q in w.items():
        for q in Q:
            r=[]
            for d in(-3,0,3):
                m=cv2.copyMakeBorder(P.get(f+d,np.zeros((500,700,3),np.uint8)),60,60,60,60,cv2.BORDER_CONSTANT);x,y=int(q[1]-X)+60,int(q[2]-580)+60;c=cv2.resize(m[max(0,y-50):y+50,max(0,x-50):x+50],(150,150))
                if d==0:cv2.circle(c,(75,75),30,(0,255,0),1)
                r.append(c)
            c=np.hstack(r);cv2.putText(c,f"{n} {f} {q[3]:.2f}",(4,14),0,.45,(0,255,255),1);S.append(c)
S+=[np.zeros((150,450,3),np.uint8)]*(-len(S)%4);cv2.imwrite(sys.argv[3],np.vstack([np.hstack(S[i:i+4]) for i in range(0,len(S),4)]));print(len(S))
