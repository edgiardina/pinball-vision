"""One frame a second for each test clip, to find drains by eye."""
import pickle, subprocess, cv2, numpy as np
for n in ("fallout_65","papa23main_78","potter_35","potter_65","summerstrk_22","tna","fallout_35"):
    x,y,w,h=pickle.load(open(f"out/t2/z/{n}.r2.pkl","rb"))["box"]
    b=subprocess.run(["ffmpeg","-v","quiet","-i",f"D:/pinball-vision-training/test/{n}.mkv","-vf",f"fps=1,scale=1920:1080,crop={w//2*2}:{h//2*2}:{x}:{y},scale=120:120","-f","rawvideo","-pix_fmt","bgr24","-"],stdout=subprocess.PIPE).stdout
    F=list(np.frombuffer(b,np.uint8).reshape(-1,120,120,3).copy())[:96]; F+=[np.zeros((120,120,3),np.uint8)]*(96-len(F))
    for i,f in enumerate(F): cv2.putText(f,str(i),(3,14),0,.45,(0,255,255),1)
    cv2.imwrite(f"out/t2/over_{n}.jpg",np.vstack([np.hstack(F[i:i+16]) for i in range(0,96,16)]))
