"""What each net sees around a moment. python t2_trace.py clip@t0-t1 ... (nets r2 and r3)"""
import sys, os, pickle, torch, numpy as np, find, ball2, gate
from net import Net
from ball_train import BallNet
P = lambda n: next(f"{d}/{n}.mkv" for d in ("data", "data_new", "data_blind") if os.path.exists(f"{d}/{n}.mkv")); find.path = P; ball2.src = P; ball2.FL = {}; gate.R = {}
net = Net(False).cuda().eval(); net.load_state_dict(torch.load("out/r3/net_all.pt"))
for a in sys.argv[1:]:
    n, w = a.split("@"); t0, t1 = map(float, w.split("-")); fo = f"out/t2/z/{n}.flip.pkl"
    if os.path.exists(fo): A, f, k = pickle.load(open(fo, "rb"))
    else: I = find.load(n); A = find.hits(net, I); f = find.flippers(A, len(I)); k = len(I); pickle.dump((A, f, k), open(fo, "wb"))
    ball2.FL[n] = f; gate.R[n] = (None, A)
    for tag in ("r2", "r3"):
        o = f"out/t2/z/{n}.{tag}.pkl"
        if os.path.exists(o): Z = pickle.load(open(o, "rb"))
        else:
            bn = BallNet(False).cuda().eval(); bn.load_state_dict(torch.load(f"out/t2/net/{tag}.pt")); Z = ball2.detect(n, bn, .08); pickle.dump(Z, open(o, "wb"))
        q = sorted(x for x in Z["D"] if t0 <= x[0]/60 <= t1 and x[3] > .15); print(f"== {n} {tag} L {Z['L']:.0f}: {len(q)} hits, {sum(x[3]>.3 for x in q)} over .3")
        print(" ".join(f"{x[0]/60:.2f}:{x[1]:.0f},{x[2]:.0f}={x[3]:.2f}" for x in q[::max(1, len(q)//45)]))
