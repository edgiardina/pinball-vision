"""One frame from the middle of every new clip, to see which game it is."""
import glob, os, subprocess, cv2, numpy as np
from concurrent.futures import ThreadPoolExecutor
F = sorted(glob.glob("D:/pinball-vision-training/new/*.mkv"))
def g(p):
    b = subprocess.run(["ffmpeg","-v","quiet","-ss","45","-i",p,"-frames:v","1","-vf","scale=480:270","-f","rawvideo","-pix_fmt","bgr24","-"], stdout=subprocess.PIPE).stdout
    m = np.frombuffer(b, np.uint8).reshape(270, 480, 3).copy() if len(b) == 388800 else np.zeros((270, 480, 3), np.uint8); cv2.putText(m, os.path.basename(p)[:-4], (5, 20), 0, .6, (0, 0, 0), 4); cv2.putText(m, os.path.basename(p)[:-4], (5, 20), 0, .6, (0, 255, 255), 2); return m
with ThreadPoolExecutor(6) as ex: M = list(ex.map(g, F))
for j in range(0, len(M), 20): q = M[j:j+20]; q += [np.zeros_like(q[0])]*(20-len(q)); cv2.imwrite(f"out/t2/look{j//20}.jpg", np.vstack([np.hstack(q[i:i+4]) for i in range(0, 20, 4)]))
print(len(M))
