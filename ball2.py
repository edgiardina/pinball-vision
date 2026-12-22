"""Track the ball with the trained detector and classify drains. python ball2.py OUTDIR clip..."""
import sys, os, pickle, subprocess, time, cv2, numpy as np, torch
from ball import geometry, drains, FPS
from ball_train import BallNet, peaks
import gate
R3, BL = pickle.load(open("out/r3/find.pkl", "rb")), pickle.load(open("out/blind3/find_all.pk", "rb")); FL = {**pickle.load(open("out/r3/flips.pkl", "rb")), **pickle.load(open("out/blind3/flips_all.pk", "rb"))}; gate.R = {**R3, **BL}
def src(n): return f"{'data_blind' if n.startswith('b_') else 'data_new' if n.startswith('new_') else 'data'}/{n}.mkv"
def detect(n, net, thr=.3):
    B = [[dict(px=f["p"][0], py=f["p"][1], L=f["L"], a=f["a"][0], b=f["a"][1]) for f in FL[n]]]; pair, pts = geometry(B)
    if not pair: return None
    (lp, lt, L1), (rp, rt, L2) = pair; L = max(L1, L2); near = [p[0][0] for p in pts if abs(p[0][1]-lp[1]) < 2*L]
    x0, x1 = int(max(0, min(near)-1.9*L)), int(min(1920, max(near)+1.9*L)); y0, y1 = int(max(0, min(lp[1], rp[1])-5*L)), int(min(1080, max(lt[1], rt[1])+1.8*L)); s = 58/L; w, h = [int(round(v*s/32))*32 for v in (x1-x0, y1-y0)]; sx, sy = (x1-x0)/w, (y1-y0)/h
    p = subprocess.Popen(["ffmpeg","-v","quiet","-threads","3","-i",src(n),"-vf",f"fps={FPS},scale=1920:1080,crop={x1-x0}:{y1-y0}:{x0}:{y0},scale={w}:{h}:flags=area","-f","rawvideo","-pix_fmt","rgb24","-"], stdout=subprocess.PIPE, bufsize=w*h*96); D = []; i = 0; tail = None; g = torch.tensor([.299, .587, .114], device="cuda")[None, :, None, None]
    while True:
        b = p.stdout.read(w*h*3*32); k = len(b)//(w*h*3)
        if not k: break
        x = torch.from_numpy(np.frombuffer(b[:k*w*h*3], np.uint8).reshape(k, h, w, 3).copy()).cuda().permute(0, 3, 1, 2).float()/255; G = (x*g).sum(1, keepdim=True); G = torch.cat([G[:1].repeat(4, 1, 1, 1) if tail is None else tail, G]); tail = G[-4:]
        with torch.no_grad(), torch.autocast("cuda"): o = net(torch.cat([x, G[2:2+k], G[:k]], 1))
        for j, d in enumerate(peaks(o.float(), thr)): D += [(i+j, q[1]*sx+x0, q[2]*sy+y0, q[0]) for q in d]
        i += k
    p.wait(); return dict(pair=pair, pts=pts, L=L, box=(x0, y0, x1-x0, y1-y0), n=i, D=D)
def link(D, L, n):
    T, live, by = [], [], {}
    for q in D: by.setdefault(q[0], []).append(q)
    for i in range(n):
        c = by.get(i, []); used = set()
        for t in sorted(live, key=lambda t: -len(t)):
            a = t[-1]; gp = i-a[0]; b = t[-3] if len(t) > 2 else t[0]; v = (np.array(a[1:3])-b[1:3])/max(1, a[0]-b[0]); p = np.array(a[1:3])+v*gp; best = None
            for u, q in enumerate(c):
                r = np.hypot(q[1]-p[0], q[2]-p[1]); lim = .4*L+.5*np.hypot(*v)*gp
                if u not in used and r < lim and (best is None or r < best[0]): best = (r, u)
            if best: used.add(best[1]); t.append(c[best[1]])
        live = [t for t in live if i-t[-1][0] < 10]
        for u, q in enumerate(c):
            if u not in used: t = [q]; live.append(t); T.append(t)
    return [np.array(t) for t in T if len(t) >= 5 and np.hypot(*np.ptp(np.array(t)[:, 1:3], 0)) > .8*L]
if __name__ == "__main__":
    from find import fold_of
    out, N = sys.argv[1], sys.argv[2:]; os.makedirs(out, exist_ok=True); fo = fold_of(); nets = {}
    for n in N:
        t0 = time.time(); k = "all" if n.startswith("b_") else fo(n).replace("all", "0")
        if k not in nets: nets[k] = BallNet(False).cuda().eval(); nets[k].load_state_dict(torch.load(f"out/b1/ball_{k}.pt"))
        Z = detect(n, nets[k])
        if Z is None: print(n, "no flipper pair", flush=True); continue
        Z["T"] = link(Z["D"], Z["L"], Z["n"]); E = [dict(e, vis=gate.visible(n, e["f"]/FPS, Z["pair"])) for e in drains(Z)]; Z["E"] = E; pickle.dump(Z, open(f"{out}/{n}.pkl", "wb"))
        print(n, "frames", Z["n"], "seen %.0f%%" % (100*len({q[0] for q in Z["D"]})/max(1, Z["n"])), "drains", [(round(float(e["f"])/FPS, 1), e["side"], len(e["t"])) for e in E if e["vis"] >= .6], "%.0fs" % (time.time()-t0), flush=True)
