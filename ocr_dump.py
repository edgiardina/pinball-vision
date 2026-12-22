"""Read all text on screen twice a second and save it, to work out which numbers are scores. python ocr_dump.py CLIP..."""
import cv2, sys, os, time, pickle, subprocess, numpy as np
from rapidocr_onnxruntime import RapidOCR
O = RapidOCR(det_use_dml=True, rec_use_dml=True, cls_use_dml=False, use_cls=False, intra_op_num_threads=1); os.makedirs("out/ocr2", exist_ok=True)
src = lambda n: f"{'data_live' if n == 'burdflip' else 'data_blind' if n.startswith('b_') else 'data_new' if n.startswith('new_') else 'data'}/{n}.mkv"
for n in sys.argv[1:]:
    p = subprocess.Popen(["ffmpeg", "-v", "quiet", "-threads", "3", "-i", src(n), "-vf", "fps=2,scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:0:0", "-f", "rawvideo", "-pix_fmt", "bgr24", "-"], stdout=subprocess.PIPE); R = []; i = 0; t0 = time.time()
    while True:
        b = p.stdout.read(1920*1080*3)
        if len(b) < 1920*1080*3: break
        r, _ = O(np.frombuffer(b, np.uint8).reshape(1080, 1920, 3), use_cls=False); R.append((i/2, [(np.array(x[0]), x[1], float(x[2])) for x in r or []])); i += 1
    pickle.dump(R, open(f"out/ocr2/{n}.pkl", "wb")); print(n, i, "frames", "%.2fs each" % ((time.time()-t0)/max(1, i)), flush=True)
