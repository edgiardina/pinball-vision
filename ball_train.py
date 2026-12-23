"""python ball_train.py FOLD|all STEPS [OUT EXTRA.pkl HELD,CLIPS]. Input is three frames, output a ball-centre heatmap. Folds hold out whole games."""
import sys, pickle, cv2, time, numpy as np, torch, torch.nn as nn, torch.nn.functional as F
from concurrent.futures import ThreadPoolExecutor
from net import Net
class BallNet(Net):
    """Colour now, plus grey from 2 and 4 frames ago. No future frames, so it works live."""
    def __init__(s, pre=True):
        super().__init__(pre); c = s.a[0]; n = nn.Conv2d(5, 64, 7, 2, 3, bias=False)
        with torch.no_grad(): n.weight[:, :3] = c.weight; n.weight[:, 3:] = c.weight.mean(1, keepdim=True)*.5
        s.a[0] = n; s.head[1] = nn.Conv2d(64, 1, 1); s.head[1].bias.data[0] = -4.; s.m = torch.tensor([.485,.456,.406,.45,.45])[None,:,None,None]; s.v = torch.tensor([.229,.224,.225,.225,.225])[None,:,None,None]
def peaks(o, thr):
    h = o[:, 0].sigmoid(); pk = (F.max_pool2d(h[:, None], 7, 1, 3)[:, 0] == h) & (h > thr); R = []
    for b in range(len(o)): y, x = pk[b].nonzero(as_tuple=True); R.append(torch.stack([h[b, y, x], x*4+2., y*4+2.], 1).float().cpu().numpy())
    return R
if __name__ == "__main__":
    from find import fold_of
    fold, steps = sys.argv[1], int(sys.argv[2]); torch.manual_seed(0); S, B, REF = 320, 16, 58.; src = sys.argv[6] if len(sys.argv) > 6 else "out/balltrain.pkl"; D = pickle.load(open(src, "rb")); mm = np.memmap(src[:-4]+".bin", np.uint8, "r") if src.endswith(".idx") else None; fo = fold_of(); OUT = sys.argv[3] if len(sys.argv) > 3 else f"out/ball_{fold}.pt"; held = set(sys.argv[5].split(",")) if len(sys.argv) > 5 else set()
    if len(sys.argv) > 4 and sys.argv[4] != "-": D.update(pickle.load(open(sys.argv[4], "rb")))
    k = lambda n: "0" if fo(n) == "all" else fo(n); out_ = lambda n: n in held or (not n.startswith("t2_") and k(n) == fold); T = {n: o for n, o in D.items() if not out_(n)}; te = [(n, s) for n, o in D.items() if out_(n) for s in o[::2 if n in held else 4]]; names = sorted(T); del D; cv2.setNumThreads(1)
    def stack(J): a, b, c = [cv2.imdecode(j if mm is None else np.array(mm[j[0]:j[0]+j[1]]), 1) for j in J]; return np.dstack([a[..., ::-1], cv2.cvtColor(b, 6), cv2.cvtColor(c, 6)])
    def sample(seed):
        r = np.random.default_rng(seed); o = T[names[r.integers(len(names))]]; J, P, X, L = o[r.integers(len(o))]; im = stack(J); h0, w0 = im.shape[:2]
        s = REF/L*np.exp(r.uniform(-.3, .3)); t = np.radians(r.normal(0, 8)); f = -1 if r.random() < .5 else 1; c = P[r.integers(len(P))]+r.uniform(-S*.4, S*.4, 2)/s if len(P) else r.uniform([0, 0], [w0, h0])
        M = np.array([[f*s*np.cos(t), -s*np.sin(t)], [f*s*np.sin(t), s*np.cos(t)]]); M = np.c_[M, S/2-M@c]
        im = np.dstack([cv2.warpAffine(im[..., :3], M, (S, S), borderMode=cv2.BORDER_REFLECT_101), cv2.warpAffine(im[..., 3:], M, (S, S), borderMode=cv2.BORDER_REFLECT_101)]).astype(np.float32)/255
        im = np.clip(im, 0, 1)**np.float32(np.exp(r.normal(0, .3))); g = np.float32(r.uniform(.6, 1.4)); im[..., :3] *= (g*r.uniform(.85, 1.15, 3)).astype(np.float32); im[..., 3:] *= g*np.float32(r.uniform(.9, 1.1))   # lamps change between frames
        if r.random() < .15: im[..., 3:] = im[..., 3:4]                                                       # repeated frames in 30 fps streams
        if r.random() < .3: im = cv2.GaussianBlur(im, (0, 0), r.uniform(.4, 1.4))
        im = np.clip(im+r.normal(0, r.uniform(0, .03), im.shape).astype(np.float32), 0, 1); h = S//4; yy, xx = np.mgrid[:h, :h]*4+2.; H = np.zeros((h, h), np.float32); I = np.ones((h, h), np.float32)
        for q in X: c = M[:, :2]@q+M[:, 2]; I[(xx-c[0])**2+(yy-c[1])**2 < 20**2] = 0                         # moving, but unsure what it is
        for q in P: c = M[:, :2]@q+M[:, 2]; H = np.maximum(H, np.exp(-((xx-c[0])**2+(yy-c[1])**2)/(2*4.5**2)).astype(np.float32))
        I[H > .05] = 1; return im.transpose(2, 0, 1), H, I
    net = BallNet().cuda(); opt = torch.optim.AdamW(net.parameters(), 1e-3, weight_decay=1e-2); sch = torch.optim.lr_scheduler.OneCycleLR(opt, 1e-3, total_steps=steps, pct_start=.1); ex = ThreadPoolExecutor(8); fut = [ex.submit(sample, i) for i in range(B*6)]; nx = B*6; t0 = time.time(); run = 0
    for it in range(steps):
        b = [f.result() for f in fut[:B]]; fut = fut[B:]+[ex.submit(sample, nx+i) for i in range(B)]; nx += B; x, H, I = [torch.from_numpy(np.stack(z)).cuda() for z in zip(*b)]
        with torch.autocast("cuda"): o = net(x)
        p = o[:, 0].float().sigmoid().clamp(1e-5, 1-1e-5); pos = H > .95; l = -(torch.where(pos, (1-p)**2*p.log(), (1-H)**4*p**2*(1-p).log())*I).sum()/pos.sum().clamp(1)
        opt.zero_grad(); l.backward(); torch.nn.utils.clip_grad_norm_(net.parameters(), 5.); opt.step(); sch.step(); run = l.item() if it == 0 else .98*run+.02*l.item()
        if it % 250 == 249: print(f"ball fold {fold} step {it+1} loss {run:.3f} {time.time()-t0:.0f}s", flush=True)
    net.eval(); torch.save(net.state_dict(), OUT); R = {}
    for i in range(0, len(te), 16):
        q = te[i:i+16]; z = []
        for n, (J, P, X, L) in q: s = REF/L; im = stack(J); im = np.dstack([cv2.resize(im[..., :3], None, fx=s, fy=s), cv2.resize(im[..., 3:], None, fx=s, fy=s)]); u = np.zeros((544, 544, 5), np.uint8); im = im[:544, :544]; u[:im.shape[0], :im.shape[1]] = im; z.append(u)
        with torch.no_grad(), torch.autocast("cuda"): Z = peaks(net(torch.from_numpy(np.stack(z)).cuda().permute(0, 3, 1, 2).float()/255).float(), .4)
        for (n, (J, P, X, L)), d in zip(q, Z):
            s = REF/L; r = R.setdefault(n, [0, 0, 0, 0, 0]); hit = [len(d) > 0 and np.hypot(d[:, 1]-a[0]*s, d[:, 2]-a[1]*s).min() < 14 for a in P]; A = np.vstack([P, X])*s
            ex_ = sum(not len(A) or np.hypot(*(A-e[1:]).T).min() > 20 for e in d)
            if len(P): r[0] += sum(hit); r[1] += len(P); r[2] += ex_
            else: r[3] += ex_ > 0; r[4] += 1
    for n, r in sorted(R.items()): print(f"UNSEEN {n}: ball {r[0]}/{r[1]}, unlabelled hits {r[2]}, blocked-view false {r[3]}/{r[4]}")
    t = np.sum(list(R.values()), 0) if R else [0]*5; print(f"TOTAL fold {fold}: ball {t[0]}/{t[1]}, unlabelled hits {t[2]}, blocked-view false {t[3]}/{t[4]}")
