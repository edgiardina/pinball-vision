"""Label the hard clips with the four fold models together. A flipper counts if its pivot stays put across many frames."""
import cv2, pickle, numpy as np, torch, torch.nn.functional as F
from net import Net, decode
from labels import path
H = {"new_nepl2":"ghostbusters","pokemon_35":"pokemon","pokemon_60":"pokemon","nyc2023_35":"banzai","nyc2023_60":"demoman","new_xbattle":"24","ironman_35":"ironman","winter_main_35":"drwho","paragon_35":"paragon","nyc_satin_35":"satin","new_nycq_satin":"satin","transformers":"transformers","nepl1_60":"nepl1","nyc_monaco_35":"monaco","new_nycs_monaco":"monaco","nyc_argosy_60":"argosy"}
NEG = ["new_ifpa2015","new_x2023_a","new_xback_b","summer_backhand_60","clash_battle_35","nyc_satin_60"]
# Hidden by glare: real flippers the models can't see, so neither a hit nor a miss there should count
GLARE = {"nyc_monaco_35":(852,486),"new_nycs_monaco":(852,486),"nyc_argosy_60":(842,482)}
nets = []
for k in range(4): m = Net(False).cuda().eval(); m.load_state_dict(torch.load(f"out/net_{k}.pt")); nets.append(m)
def grab(n, k):
    c = cv2.VideoCapture(path(n)); T = c.get(7)/c.get(5); out = []
    for t in np.linspace(.02, .97, k):
        c.set(0, t*T*1000); ok, f = c.read()
        if ok: out.append(cv2.resize(f, (960, 540), interpolation=cv2.INTER_AREA))
    return out
from concurrent.futures import ThreadPoolExecutor
ex = ThreadPoolExecutor(5); J = {n: ex.submit(grab, n, 60) for n in H}; K = {n: ex.submit(grab, n, 12) for n in NEG}
D, S = {}, []
for n, g in H.items():
    I = J.pop(n).result(); Z = []
    for i in range(0, len(I), 8):
        x = F.pad(torch.from_numpy(np.stack([q[:, :, ::-1].transpose(2, 0, 1) for q in I[i:i+8]])).cuda().float()/255, (0, 0, 0, 4))
        with torch.no_grad(), torch.autocast("cuda"): o = [m(x).float() for m in nets]
        w = torch.stack([q[:, :1].sigmoid() for q in o]); h = w.mean(0).clamp(1e-4, 1-1e-4); v = (torch.stack([q[:, 1:] for q in o])*w).sum(0)/w.sum(0)
        Z += decode(torch.cat([torch.logit(h), v], 1), .2)
    A = np.concatenate([np.c_[z, np.full(len(z), i)] for i, z in enumerate(Z) if len(z)]); piv = []
    for q in A[np.argsort(-A[:, 0])]:
        if all(np.hypot(*(q[1:3]-p)) > 12 for p in piv):
            near = A[np.hypot(A[:, 1]-q[1], A[:, 2]-q[2]) < 9]
            if len(set(near[:, 5])) > .3*len(I) and near[:, 0].mean() > .3: piv.append(np.median(near[:, 1:3], 0))
    out = []
    for im, z in zip(I, Z):
        P, ign = [], []
        for p in piv:
            d = np.hypot(z[:, 1]-p[0], z[:, 2]-p[1]) if len(z) else np.array([99.]); j = d.argmin()
            if d[j] < 9 and z[j, 0] > .4: P.append([*p, *z[j, 3:5], 0])
            else: ign.append(p)
        ign += [z[j, 1:3] for j in range(len(z)) if all(np.hypot(*(z[j, 1:3]-p)) > 9 for p in piv)]
        if n in GLARE and all(np.hypot(*(np.array(GLARE[n])-p)) > 20 for p in piv): ign.append(np.array(GLARE[n], float))
        if P: out.append((cv2.imencode(".jpg", im, [1, 95])[1], np.array(P, np.float32), np.array(ign, np.float32).reshape(-1, 2)))
    D[n] = (g, out); print(n, len(out), "frames, pivots", [tuple(int(v) for v in p) for p in piv], flush=True)
    c = np.array(piv); cx = int(np.clip(np.median(c[:, 0])-125, 0, 710)) if len(piv) else 300; row = []
    for b, P, ig in [out[i] for i in np.linspace(0, len(out)-1, 4).astype(int)]:
        im = cv2.convertScaleAbs(cv2.imdecode(b, 1), alpha=1.2, beta=10)
        for q in P: cv2.line(im, tuple(np.int32(q[:2])), tuple(np.int32(q[2:4])), (0,255,0), 1); cv2.circle(im, tuple(np.int32(q[:2])), 3, (255,0,255), 1)
        for q in ig: cv2.circle(im, tuple(np.int32(q)), 9, (0,0,255), 1)
        row.append(im[230:540, cx:cx+250])
    r = np.hstack(row); cv2.putText(r, n, (5, 18), 0, .6, (0,0,0), 4); cv2.putText(r, n, (5, 18), 0, .6, (0,255,0), 1); S.append(r)
for n in NEG: D[n] = ("neg", [(cv2.imencode(".jpg", i, [1, 95])[1], np.zeros((0, 5), np.float32), np.zeros((0, 2), np.float32)) for i in K[n].result()])
pickle.dump(D, open("out/train2.pkl", "wb")); S.append(S[0]*0)
cv2.imwrite("out/rl0.jpg", np.vstack(S[:9])); cv2.imwrite("out/rl1.jpg", np.vstack(S[9:]))
