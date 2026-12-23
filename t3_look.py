"""One small frame per clip in a folder, twelve to a sheet, to see which game it is. python t3_look.py FOLDER OUT"""
import sys, glob, os, subprocess, cv2, numpy as np
from concurrent.futures import ThreadPoolExecutor
D, O = sys.argv[1:3]; F = sorted(glob.glob(f"D:/pinball-vision-training/{D}/*.mkv"))
def one(p):
    r = subprocess.run(["ffmpeg", "-v", "quiet", "-ss", "45", "-i", p, "-frames:v", "1", "-vf", "scale=640:360", "-f", "rawvideo", "-pix_fmt", "bgr24", "-"], stdout=subprocess.PIPE).stdout
    a = np.frombuffer(r, np.uint8).reshape(360, 640, 3).copy() if len(r) == 691200 else np.zeros((360, 640, 3), np.uint8)
    cv2.putText(a, os.path.basename(p)[:-4], (8, 350), 0, .9, (0, 0, 0), 5); cv2.putText(a, os.path.basename(p)[:-4], (8, 350), 0, .9, (0, 255, 255), 2); return a
with ThreadPoolExecutor(3) as ex: A = list(ex.map(one, F))
for i in range(0, len(A), 12):
    q = A[i:i+12]; q += [np.zeros_like(q[0])]*(12-len(q)); cv2.imwrite(f"{O}_{i//12}.jpg", np.vstack([np.hstack(q[j:j+3]) for j in range(0, 12, 3)]))
print(len(F), "clips")
