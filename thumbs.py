import cv2,sys,numpy as np
n,x,y,w,h,step=sys.argv[1],*map(int,sys.argv[2:7]);c=cv2.VideoCapture(f"data/{n}.mkv");R=[];i=0
while c.grab():
    if i%(step*60)==0:
        f=c.retrieve()[1][y:y+h,x:x+w];f=cv2.resize(f,(300,int(300*h/w)));cv2.putText(f,str(i//60),(5,22),0,.7,(0,255,0),2);R.append(f)
    i+=1
while len(R)%8:R.append(R[0]*0)
cv2.imwrite(f"out/{n}.th.jpg",np.vstack([np.hstack(R[k:k+8]) for k in range(0,len(R),8)]))
