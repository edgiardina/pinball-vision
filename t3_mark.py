"""Random frames from the test clips for marking the ball by hand. Shows no model output, so the marks can't lean on it."""
import os, glob, pickle, subprocess, cv2, numpy as np
from concurrent.futures import ProcessPoolExecutor
D = "D:/pinball-vision-training/blind/"; K = 36
def one(n):
    cv2.setNumThreads(1); Z = pickle.load(open(f"out/t2/z/{n}.r3.pkl", "rb"))
    if Z is None: return n, None, []
    x0, y0, w, h = Z["box"]; w, h = w//2*2, h//2*2; F = sorted(int(f) for f in np.random.default_rng(11).choice(np.arange(30, Z["n"]-30), K, replace=False)); I = []
    p = subprocess.Popen(["ffmpeg","-v","quiet","-threads","2","-i",D+n+".mkv","-vf",f"fps=60,scale=1920:1080,crop={w}:{h}:{x0}:{y0}","-f","rawvideo","-pix_fmt","bgr24","-"], stdout=subprocess.PIPE, bufsize=w*h*6); buf = []
    for i in range(F[-1]+1):
        b = p.stdout.read(w*h*3)
        if len(b) < w*h*3: break
        buf = (buf+[b])[-5:]
        if i in F: I.append((i, [np.frombuffer(q, np.uint8).reshape(h, w, 3) for q in (buf[-1], buf[0])]))
    p.stdout.close(); p.kill(); return n, Z["box"], I
if __name__ == "__main__":
    N = sorted(os.path.basename(p)[:-4] for p in glob.glob(D+"*.mkv")); M = {}
    with ProcessPoolExecutor(4) as ex:
        for n, box, I in ex.map(one, N):
            if box is None: print(n, "no flippers"); continue
            print(n, box, len(I), flush=True); M[n] = (box, [i for i, _ in I]); T = []
            for i, (im, old) in I:
                im = cv2.resize(im, (400, 400)); s, u = 400/box[2], 400/box[3]
                for k in range(50, box[2], 50): cv2.putText(im, str(k), (int(k*s)-10, 10), 0, .35, (0, 255, 255), 1); cv2.line(im, (int(k*s), 12), (int(k*s), 18), (0, 255, 255), 1)
                for k in range(50, box[3], 50): cv2.putText(im, str(k), (0, int(k*u)+4), 0, .35, (0, 255, 255), 1); cv2.line(im, (24, int(k*u)), (30, int(k*u)), (0, 255, 255), 1)
                cv2.putText(im, f"#{i}", (320, 24), 0, .5, (0, 0, 0), 3); cv2.putText(im, f"#{i}", (320, 24), 0, .5, (0, 255, 0), 1); T.append(cv2.copyMakeBorder(im, 2, 2, 2, 2, cv2.BORDER_CONSTANT))
            for j in range(0, len(T), 12): a = T[j:j+12]; a += [a[0]*0]*(12-len(a)); cv2.imwrite(f"out/t3/mark/{n}_{j//12}.png", np.vstack([np.hstack(a[q:q+4]) for q in (0, 4, 8)]))
    pickle.dump(M, open("out/t3/mark/frames.pk", "wb"))
