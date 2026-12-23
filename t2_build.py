"""Cut training examples from the new clips: balls the old model saw, missed or half saw, and lights it took for a ball. python t2_build.py TAG OUT"""
import sys, os, glob, json, pickle, subprocess, cv2, numpy as np
from concurrent.futures import ProcessPoolExecutor
import t2_label
S = 400; BAD = json.load(open(f"out/t2/review{'' if t2_label.TAG == 'old' else '_'+t2_label.TAG}.json"))      # from looking at the sheets: clips to drop, and which spots are lights
def one(n, k=200):
    cv2.setNumThreads(1); rng = np.random.default_rng(0); Z, O = t2_label.labels(n)
    if Z is None or n in BAD["drop"]: return n, []
    L = Z["L"]; at = lambda k: [q if isinstance(q, list) else t2_label.spots(Z)[q][:2] for q in BAD.get(k, {}).get(n, [])]; lights = at("lights"); near = lambda x, y: any(np.hypot(x-a, y-b) < .16*L for a, b in lights)
    # the sheets showed weak points at the ends of tracks are often a flipper tip or an insert, and gap points are often wrong
    H = [q[:2] for q in t2_label.spots(Z)]; sure = {f: [q for q in v if q[2] == "sure"] for f, v in O.items()}
    side = lambda f, x, y, d: any(np.hypot(x-q[0], y-q[1]) < .9*L for j in (1, 2, 3) for q in sure.get(f+d*j, []))
    def rule(f, x, y, k):
        if near(x, y) or k == "gap": return "maybe"
        if k == "weak" and (any(np.hypot(x-a, y-b) < .25*L for a, b in H) or not (side(f, x, y, -1) and side(f, x, y, 1))): return "maybe"
        return k
    O = {f: [(x, y, rule(f, x, y, k)) for x, y, k in v] for f, v in O.items()}
    for x, y in at("balls"):      # a held ball, checked by eye
        for q in Z["D"]:
            if q[3] > .35 and np.hypot(q[1]-x, q[2]-y) < .16*L: v = [c for c in O.get(int(q[0]), []) if np.hypot(c[0]-q[1], c[1]-q[2]) > .15*L]; O[int(q[0])] = v+[(q[1], q[2], "still")]
    P = {f: [q[:2] for q in v if q[2] != "maybe"] for f, v in O.items()}; X = {f: [q[:2] for q in v if q[2] == "maybe" and not near(*q[:2])] for f, v in O.items()}
    A = [(f, *q) for f, v in O.items() for q in v if f > 6]; want = {}
    for kind, m in (("sure", k//2), ("weak", k//3), ("still", k//3)):
        a = [q for q in A if q[3] == kind]
        for i in rng.choice(len(a), min(m, len(a)), replace=False) if a else []: want.setdefault(a[i][0], []).append(a[i][1:3])
    N = [(int(q[0]), q[1], q[2]) for q in Z["D"] if near(q[1], q[2]) and q[0] > 6]; m = min(20*len(lights), 80)
    for i in rng.choice(len(N), min(m, len(N)), replace=False) if N else []: want.setdefault(N[i][0], []).append(N[i][1:])
    if not want: return n, []
    x0, y0, w, h = Z["box"]; x0, y0, x1, y1 = max(0, x0-100)//2*2, max(0, y0-100)//2*2, min(1920, x0+w+100)//2*2, min(1080, y0+h+100)//2*2; w, h = x1-x0, y1-y0; out = []; buf = []; bx = Z["box"]
    p = subprocess.Popen(["ffmpeg","-v","quiet","-hwaccel","cuda","-threads","2","-i",t2_label.vid(n),"-vf",f"fps=60,scale=1920:1080,crop={w}:{h}:{x0}:{y0}","-frames:v",str(max(want)+1),"-f","rawvideo","-pix_fmt","bgr24","-"], stdout=subprocess.PIPE, bufsize=w*h*6)
    for i in range(max(want)+1):
        b = p.stdout.read(w*h*3)
        if len(b) < w*h*3: break
        buf = (buf+[b])[-5:]
        for x, y in want.get(i, []):
            # stay inside the area the old model searched, so nothing unlabelled is treated as empty playfield
            lo, hi = bx[0]-x0, max(bx[0]-x0, bx[0]+bx[2]-x0-S); cx = int(np.clip(x-x0+rng.integers(-130, 131)-S//2, lo, hi)); lo, hi = bx[1]-y0, max(bx[1]-y0, bx[1]+bx[3]-y0-S); cy = int(np.clip(y-y0+rng.integers(-130, 131)-S//2, lo, hi))
            cx, cy = min(cx, max(0, w-S)), min(cy, max(0, h-S)); J = [cv2.imencode(".jpg", np.frombuffer(q, np.uint8).reshape(h, w, 3)[cy:cy+S, cx:cx+S], [1, 93])[1] for q in (buf[-1], buf[-3], buf[0])]
            g = lambda D: np.array([(a-x0-cx, c-y0-cy) for a, c in D.get(i, [])], np.float32).reshape(-1, 2); out.append((J, g(P), g(X), L))
    p.stdout.close(); p.kill(); return n, out
if __name__ == "__main__":
    T = {os.path.basename(p)[:-4] for d in ("test/", "blind/") for p in glob.glob(t2_label.D.replace("train/", d)+"*.mkv")}; N = sorted(os.path.basename(p)[:-5-len(t2_label.TAG)] for p in glob.glob(f"out/t2/z/*.{t2_label.TAG}.pkl")); N = [n for n in N if n not in T]; D = {}
    # Straight to one flat file plus an index, clip by clip, so memory use stays small. python t2_build.py OUT [OLD.pkl]
    I = {}; R = []; r = np.random.default_rng(1); at = 0; f = open(sys.argv[1]+".bin", "wb")
    def put(n, o):
        global at
        I[n] = []
        for J, P, X, L in o:
            K = []
            for j in J: b = j.tobytes(); f.write(b); K.append((at, len(b))); at += len(b)
            I[n].append((K, P, X, L))
    if len(sys.argv) > 2:
        old = pickle.load(open(sys.argv[2], "rb"))
        for n in list(old): put(n, old.pop(n))
        del old
    with ProcessPoolExecutor(5) as ex:
        for i in range(0, len(N), 10):
            for n, o in ex.map(one, N[i:i+10]):
                print(n, len(o), flush=True)
                if not o: continue
                put("t2_"+n, o); q = []      # what the net will learn from: balls ringed green, left-out spots blue
                for j in r.choice(len(o), min(9, len(o)), replace=False):
                    J, P, X, L = o[j]; m = cv2.imdecode(J[0], 1)
                    for a in P: cv2.circle(m, tuple(int(v) for v in a), 24, (0, 255, 0), 2)
                    for a in X: cv2.circle(m, tuple(int(v) for v in a), 24, (255, 120, 0), 1)
                    q.append(cv2.resize(cv2.copyMakeBorder(m, 0, max(0, S-m.shape[0]), 0, max(0, S-m.shape[1]), cv2.BORDER_CONSTANT), (190, 190)))
                q += [np.zeros((190, 190, 3), np.uint8)]*(9-len(q)); m = np.hstack(q); cv2.putText(m, n, (4, 16), 0, .5, (0, 255, 255), 2); R.append(m); o = None
    f.close(); pickle.dump(I, open(sys.argv[1]+".idx", "wb"))
    for j in range(0, len(R), 8): cv2.imwrite(f"out/t2/ex_{t2_label.TAG}{j//8}.jpg", np.vstack(R[j:j+8]))
    print(len(I), "clips,", sum(map(len, I.values())), "examples,", at//2**20, "MB")
