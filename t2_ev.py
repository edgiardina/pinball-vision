"""Strips around drain calls: python t2_ev.py OUT.jpg clip@t ... (lower playfield, from 1.4 s before to 1 s after)"""
import sys, os, re, subprocess, cv2, numpy as np
from concurrent.futures import ThreadPoolExecutor
def strip(a):
    n, t = a.split("@"); t = float(t); p = next(f"{d}/{n}.mkv" for d in ("data", "data_new", "data_blind", "D:/pinball-vision-training/test") if os.path.exists(f"{d}/{n}.mkv")); A = []
    for o in ("e_r2", "e_r2t"):
        f = f"out/t2/{o}/{n}.txt"
        if os.path.exists(f): A = [tuple(map(float, q)) for q in re.findall(r"arm (\d+) (\d+) L(\d+)", open(f).read())]
    A.sort(key=lambda q: -q[1]); y = np.mean([q[1] for q in A[:2]]); x = np.mean([q[0] for q in A[:2]]); L = A[0][2]; w = int(L*5.6)//2*2; h = int(L*5)//2*2; x0 = int(np.clip(x-w/2, 0, 1920-w)); y0 = int(np.clip(y-h*.62, 0, 1080-h)); s = max(0, t-1.4)
    b = subprocess.run(["ffmpeg","-v","quiet","-ss",f"{s:.2f}","-i",p,"-t","2.5","-vf",f"fps=8,scale=1920:1080,crop={w}:{h}:{x0}:{y0},scale=186:166","-f","rawvideo","-pix_fmt","bgr24","-"], stdout=subprocess.PIPE).stdout
    F = list(np.frombuffer(b, np.uint8)[:len(b)//(186*166*3)*186*166*3].reshape(-1, 166, 186, 3).copy())[:20]; F += [np.zeros((166, 186, 3), np.uint8)]*(20-len(F))
    for i, f in enumerate(F): cv2.putText(f, f"{s+i/8-t:+.1f}", (3, 162), 0, .4, (0, 255, 255), 1)
    r = np.vstack([np.hstack(F[:10]), np.hstack(F[10:])]); cv2.putText(r, a, (4, 14), 0, .5, (0, 255, 0), 2); return r
with ThreadPoolExecutor(4) as ex: cv2.imwrite(sys.argv[1], np.vstack(list(ex.map(strip, sys.argv[2:]))))
