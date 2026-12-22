"""Video in, flippers out. The network proposes flippers per frame; only pivots that persist and swing between two angles count.
python find.py ROUND clip... uses, for each clip, a model that never trained on that game."""
import sys, os, glob, pickle, subprocess, numpy as np, torch, torch.nn.functional as F
from concurrent.futures import ThreadPoolExecutor
from net import Net, decode
from labels import path
import truth
def fold_of():
    A, B = (pickle.load(open(f"out/{f}.pkl", "rb")) for f in ("train", "train2")); G = sorted({v[0] for v in A.values()}); G += sorted({v[0] for v in B.values()}-set(G)-{"neg"})
    g = {n: v[0] for D in (A, B) for n, v in D.items()}
    g.update({n: g[m] for n, m in {"pokemon_60":"pokemon_35","nepl1_35":"nepl1_60","nyc_monaco_60":"nyc_monaco_35","nyc_argosy_35":"nyc_argosy_60","paragon_60":"paragon_35","new_xback_a":"summer_open_35"}.items()})
    g.update({f"new_pint17_{i}": "ebd" for i in range(1, 8)}); return lambda n: str(G.index(g[n]) % 4) if g.get(n) in G else "all"
def load(n, fps=4):
    b = subprocess.run(["ffmpeg","-v","quiet","-threads","2","-i",path(n),"-vf",f"fps={fps},scale=960:540:flags=area,format=rgb24","-f","rawvideo","-"], stdout=subprocess.PIPE).stdout
    return np.frombuffer(b, np.uint8).reshape(-1, 540, 960, 3)
def hits(net, I):
    Z = []
    for i in range(0, len(I), 16):
        x = F.pad(torch.from_numpy(I[i:i+16].copy()).cuda().permute(0, 3, 1, 2).float()/255, (0, 0, 0, 4))
        with torch.no_grad(), torch.autocast("cuda"): Z += decode(net(x).float(), .08, 20)
    return np.concatenate([np.c_[z, np.full(len(z), i)] for i, z in enumerate(Z)]) if Z else np.zeros((0, 6))
def flippers(A, n):
    """Group hits by pivot, then split each group's angles into rest and raised."""
    used, out = np.zeros(len(A), bool), []
    for j in np.argsort(-A[:, 0]):
        if used[j]: continue
        m = ~used & (np.hypot(A[:, 1]-A[j, 1], A[:, 2]-A[j, 2]) < 9); used |= m; q = A[m]
        if len(q) < 8: continue
        p = np.median(q[:, 1:3], 0); v = q[:, 3:5]-q[:, 1:3]; L = np.median(np.hypot(*v.T)); a = np.unwrap(np.r_[np.arctan2(*np.median(v, 0)[::-1]), np.arctan2(v[:, 1], v[:, 0])], period=2*np.pi)[1:]
        a0 = np.median(a); a = a0+(a-a0+np.pi) % (2*np.pi)-np.pi; c = np.sort(a)[[2, -3]]          # a flip can be a handful of frames, so start from the extremes
        for _ in range(8): k = np.abs(a-c[0]) < np.abs(a-c[1]); c = np.array([np.median(a[k]) if k.any() else c[0], np.median(a[~k]) if (~k).any() else c[1]])
        tight = (np.abs(a-np.where(k, c[0], c[1])) < .22).mean(); out.append(dict(p=p, L=L, a=c, n=len(set(q[:, 5])), few=min(k.sum(), (~k).sum()), swing=c[1]-c[0], tight=tight, score=q[:, 0].mean()))
    top = max([f["n"] for f in out] or [1])        # frames with the playfield on screen, whatever else the stream cut to
    # Either it clearly swings, or the network is sure about it throughout and it just hasn't been caught raised yet
    for f in out: f["moves"] = .3 < f["swing"] < 1.7 and f["few"] >= 3 and f["tight"] > .7
    return [f for f in out if (f["moves"] or (f["score"] > .5 and f["n"] > .5*top)) and f["n"] > .15*top and f["n"] >= 15 and f["score"] > .15]
if __name__ == "__main__":
    r, N = sys.argv[1], sys.argv[2:] or sorted(os.path.basename(p)[:-4] for d in ("data", "data_new") for p in glob.glob(f"{d}/*.mkv")); fo = fold_of(); nets = {}; R = {}; T = [0]*3; ex = ThreadPoolExecutor(2); J = []
    for i, n in enumerate(N):
        while len(J) < min(len(N), i+2): J.append(ex.submit(load, N[len(J)]))
        I = J[i].result(); J[i] = None; k = fo(n)
        if k not in nets: nets[k] = Net(False).cuda().eval(); nets[k].load_state_dict(torch.load(f"out/{r}/net_{k}.pt"))
        A = hits(nets[k], I); f = flippers(A, len(I)); R[n] = (k, A, f); t = truth.look(n); s = ""
        if t: h = [any(np.hypot(*(x["p"]+x["L"]*.5*np.mean([[np.cos(b), np.sin(b)] for b in x["a"]], 0)-q)) < 20 for x in f) for q in t]; T[sum(h)] += 1; s = f"MAIN {sum(h)}/2"
        print(f"{n} [{k}] {len(I)}f {s} | "+" ".join("(%d,%d %df s%.2f%s)" % (*x["p"], x["n"], x["score"], "" if x["moves"] else " still") for x in f), flush=True)
    print("scored clips: both", T[2], "one", T[1], "none", T[0]); pickle.dump(R, open(f"out/{r}/find{os.environ.get('PART', '')}.pkl", "wb"))
