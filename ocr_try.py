"""Can a stock offline text reader find scores? One frame per clip, print anything that looks like a score."""
import cv2, glob, os, re, sys, time, numpy as np
from concurrent.futures import ThreadPoolExecutor
from rapidocr_onnxruntime import RapidOCR
P = sorted(glob.glob("data/*.mkv")+glob.glob("data_new/*.mkv")+glob.glob("data_blind/*.mkv")); k, n = int(sys.argv[1]), int(sys.argv[2]); O = RapidOCR(intra_op_num_threads=3)
for p in P[k::n]:
    c = cv2.VideoCapture(p); c.set(0, 40000); ok, f = c.read()
    if not ok: continue
    f = cv2.resize(f, (1920, 1080)); name = os.path.basename(p)[:-4]; cv2.imwrite(f"out/ocr/{name}.jpg", f); t = time.time(); r, _ = O(f); t = time.time()-t
    s = [(x[1], round(float(x[2]), 2), int(np.mean([q[0] for q in x[0]])), int(np.mean([q[1] for q in x[0]])), int(x[0][3][1]-x[0][0][1])) for x in r or [] if len(re.sub(r"\D", "", x[1])) >= 3 and len(re.sub(r"[\d,. ]", "", x[1])) <= 1]
    print(f"{name} {t:.1f}s", s[:9], flush=True)
