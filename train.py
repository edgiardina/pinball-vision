"""python train.py FOLD|all STEPS. Folds hold out whole games."""
import sys, pickle, cv2, time, zlib, numpy as np, torch, torch.nn.functional as F
from concurrent.futures import ThreadPoolExecutor
from net import Net, decode
fold, steps = sys.argv[1], int(sys.argv[2]); K = 4; torch.manual_seed(0); rng = np.random.default_rng(0); S = 416; B = 16
D = pickle.load(open("out/train.pkl", "rb")); G = sorted({g for g, _ in D.values()}); D2 = pickle.load(open("out/train2.pkl", "rb"))
G += sorted({g for g, _ in D2.values()}-set(G)-{"neg"}); out = set() if fold == "all" else set(G[int(fold)::K])
cv2.setNumThreads(1)
dec = lambda b: cv2.cvtColor(cv2.imdecode(b, 1), cv2.COLOR_BGR2RGB)
tr = {}; te = []
for n, (g, o) in D.items(): (te.extend((n, g, b, p) for b, p in o[::4]) if g in out else tr.setdefault(g, []).extend((b, p, None) for b, p in o))
for n, (g, o) in D2.items():
    if g not in out: tr.setdefault(g, []).extend((b, p, i) for b, p, i in o)
games = sorted(tr)
def paint(im, P, r):
    """Repaint flippers with random colours and patterns, since most real examples are plain white or yellow."""
    im = im.copy(); h, w = im.shape[:2]; k = r.integers(4); c = r.integers(0, 256, (3, 3)); n = int(r.integers(3, 8)); yy, xx = np.mgrid[:h, :w]
    for q in P:
        p, t = q[:2], q[2:4]; L = np.hypot(*(t-p)); u = (t-p)/max(L, 1); x0, y0 = np.maximum(np.minimum(p, t)-L*.4, 0).astype(int); x1, y1 = (np.maximum(p, t)+L*.4).astype(int)+1
        X, Y = xx[y0:y1, x0:x1]-p[0], yy[y0:y1, x0:x1]-p[1]; a = X*u[0]+Y*u[1]; b = -X*u[1]+Y*u[0]; f = np.clip(a/max(L, 1), 0, 1); d = np.hypot(a-f*L, b)-L*(.17-.06*f)
        cell = L/n; i = ((a//cell+b//cell) % 2 if k == 0 else (a//cell) % 2 if k == 1 else np.zeros_like(a)).astype(int)
        T = c[i].astype(np.float32)
        if k == 3: T = cv2.resize(r.integers(0, 256, (max(2, (y1-y0)//4), max(2, (x1-x0)//4), 3)).astype(np.uint8), (X.shape[1], X.shape[0]), interpolation=cv2.INTER_CUBIC).astype(np.float32)
        T = np.where((d > -L*.045)[..., None], c[2], T); al = np.clip(.5-d, 0, 1)[..., None]*r.uniform(.6, 1); im[y0:y1, x0:x1] = im[y0:y1, x0:x1]*(1-al)+T*al
    return im
def sample(seed):
    r = np.random.default_rng(seed); l = tr[games[r.integers(len(games))]]; b, P, ig = l[r.integers(len(l))]; im = dec(b); im = paint(im, P, r) if len(P) and r.random() < .35 else im; a = P[r.integers(len(P))] if len(P) else np.r_[r.uniform([0, 0], [960, 540]), 0, 0, 0]; a = a if len(P) else np.r_[a[:2], a[:2], 0]; s = np.exp(r.uniform(np.log(.6), np.log(1.7))); t = np.radians(r.normal(0, 7)); f = -1 if r.random() < .5 else 1
    c = (a[:2]+a[2:4])/2+r.uniform(-S*.42, S*.42, 2)/s if r.random() < .85 else r.uniform([0, 0], [960, 540])
    m = .3*S/s; c = np.clip(c, [min(m, 480), min(m, 270)], [max(960-m, 480), max(540-m, 270)])      # keep crops mostly inside the frame
    M = np.array([[f*s*np.cos(t), -s*np.sin(t)], [f*s*np.sin(t), s*np.cos(t)]]); M = np.c_[M, S/2-M@c]
    im = cv2.warpAffine(im, M, (S, S), flags=cv2.INTER_AREA if s < 1 else cv2.INTER_LINEAR).astype(np.float32)/255
    if r.random() < .3: im = im[:, :, r.permutation(3)]                                       # colour must not matter much
    im = np.clip(im, 0, 1)**np.exp(r.normal(0, .35))*r.uniform(.6, 1.4, 3)+r.normal(0, .05)
    if r.random() < .3: im = im.mean(2, keepdims=True)*np.ones(3)
    if r.random() < .3: im = cv2.GaussianBlur(im, (0, 0), r.uniform(.4, 1.6))
    if r.random() < .4:                                                                     # glare
        x, y = r.uniform(0, S, 2); yy, xx = np.mgrid[:S, :S]; im = im+(r.uniform(.3, 1)*np.exp(-((xx-x)**2+(yy-y)**2)/(2*r.uniform(8, 50)**2)))[..., None]
    im = np.clip(im+r.normal(0, r.uniform(0, .04), im.shape), 0, 1).astype(np.float32)
    Q = np.c_[P[:, :2]@M[:, :2].T+M[:, 2], P[:, 2:4]@M[:, :2].T+M[:, 2]]; h = S//4; yy, xx = np.mgrid[:h, :h]*4+2.; H = np.zeros((h, h), np.float32); V = np.zeros((2, h, h), np.float32); W = np.zeros((h, h), np.float32)
    for q in Q:
        d = (xx-q[0])**2+(yy-q[1])**2; g = np.exp(-d/(2*5.**2)); H = np.maximum(H, g); m = d < 8**2; V[0][m] = (q[2]-xx[m])/40; V[1][m] = (q[3]-yy[m])/40; W[m] = 1
    # An unlabelled upper flipper may be anywhere above the main pair in the playfield, so don't punish hits there
    I = np.ones((h, h), np.float32)
    if not len(P): return im.transpose(2, 0, 1), H, V, W, I
    L = max(np.hypot(*(P[:, 2:4]-P[:, :2]).T)); lo = P[P[:, 1] > P[:, 1].max()-L]; Mi = cv2.invertAffineTransform(M)
    ox, oy = Mi[0, 0]*xx+Mi[0, 1]*yy+Mi[0, 2], Mi[1, 0]*xx+Mi[1, 1]*yy+Mi[1, 2]
    I[(oy < lo[:, 1].min()-.8*L) & (ox > lo[:, 0].min()-2*L) & (ox < lo[:, 0].max()+2*L)] = .1
    for q in (ig if ig is not None else []): c = M[:, :2]@q+M[:, 2]; I[(xx-c[0])**2+(yy-c[1])**2 < 16**2] = 0
    I[H > .05] = 1
    return im.transpose(2, 0, 1), H, V, W, I
if steps == 0:
    X = [sample(i) for i in range(400)]; X = [x for x in X if x[1].max() > .9][:24]; I = [(x[0].transpose(1, 2, 0)[..., ::-1]*255).astype(np.uint8) for x in X]
    cv2.imwrite("out/aug.jpg", cv2.resize(np.vstack([np.hstack(I[j:j+8]) for j in (0, 8, 16)]), None, fx=.5, fy=.5)); sys.exit()
net = Net().cuda(); opt = torch.optim.AdamW(net.parameters(), 1e-3, weight_decay=1e-2); sch = torch.optim.lr_scheduler.OneCycleLR(opt, 1e-3, total_steps=steps, pct_start=.1); t0 = time.time(); run = 0
cv2.setNumThreads(1); ex = ThreadPoolExecutor(8); base = 10**6*(0 if fold == "all" else int(fold)+1)
fut = [ex.submit(sample, base+i) for i in range(B*6)]; nx = B*6
for it in range(steps):
    b = [f.result() for f in fut[:B]]; fut = fut[B:]+[ex.submit(sample, base+nx+i) for i in range(B)]; nx += B
    x, H, V, W, I = [torch.from_numpy(np.stack(z)).cuda(non_blocking=True) for z in zip(*b)]
    with torch.autocast("cuda"): o = net(x)
    o = o.float(); p = o[:, 0].sigmoid().clamp(1e-5, 1-1e-5); pos = H > .97
    l = -(torch.where(pos, (1-p)**2*p.log(), (1-H)**4*p**2*(1-p).log())*I).sum()/pos.sum().clamp(1)+2*(F.smooth_l1_loss(o[:, 1:], V, reduction="none", beta=.1).sum(1)*W).sum()/W.sum().clamp(1)
    opt.zero_grad(); l.backward(); torch.nn.utils.clip_grad_norm_(net.parameters(), 5.); opt.step(); sch.step(); run = l.item() if it == 0 else .98*run+.02*l.item()
    if it % 300 == 299: print(f"fold {fold} step {it+1} loss {run:.3f} {time.time()-t0:.0f}s", flush=True)
net.eval(); torch.save(net.state_dict(), f"out/net_{fold}.pt"); R = {}
for i in range(0, len(te), 8):
    x = torch.from_numpy(np.stack([dec(b).transpose(2, 0, 1) for _, _, b, _ in te[i:i+8]])).cuda().float()/255; x = F.pad(x, (0, 0, 0, 4))
    with torch.no_grad(), torch.autocast("cuda"): Z = decode(net(x).float())
    for (n, g, _, P), z in zip(te[i:i+8], Z):
        L = np.hypot(*(P[:, 2:4]-P[:, :2]).T); lo = P[:, 1].max()-L.max(); r = R.setdefault(n, [0, 0, 0, 0, []])
        for q, l in zip(P, L):
            d = np.hypot(z[:, 1]-q[0], z[:, 2]-q[1]) if len(z) else np.array([99.]); e = np.hypot(z[:, 3]-q[2], z[:, 4]-q[3]) if len(z) else d; hit = (d < .4*l) & (e < .5*l); main = q[1] > lo
            r[0 if main else 2] += hit.any(); r[1 if main else 3] += 1
        r[4].append(sum(z[:, 2] > lo)-sum(P[:, 1] > lo) if len(z) else -sum(P[:, 1] > lo))
for n, r in sorted(R.items()): print(f"fold {fold} UNSEEN {n}: main {r[0]}/{r[1]} upper {r[2]}/{r[3]} extra-per-frame {np.mean(r[4]):+.2f}")
