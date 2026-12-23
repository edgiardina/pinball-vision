"""Find flippers and track the ball on the downloaded clips. python t2_track.py train|test [ball weights] [tag]"""
import sys, os, glob, pickle, time, cv2, numpy as np, torch
import find, ball2, gate
from net import Net
from ball_train import BallNet
part = sys.argv[1]; W = sys.argv[2] if len(sys.argv) > 2 else "out/b1/ball_all.pt"; tag = sys.argv[3] if len(sys.argv) > 3 else "old"; D = f"D:/pinball-vision-training/{part}/"
OWN = part == "own"; from labels import path; P = lambda n: path(n) if OWN else D+n+".mkv"; find.path = P; ball2.src = P; ball2.FL = {}; gate.R = {}
net = Net(False).cuda().eval(); net.load_state_dict(torch.load("out/r3/net_all.pt")); bn = BallNet(False).cuda().eval(); bn.load_state_dict(torch.load(W))
for n in (sorted(pickle.load(open("out/t2/own.pkl", "rb"))) if OWN else sorted(os.path.basename(p)[:-4] for p in glob.glob(D+"*.mkv"))):
    o = f"out/t2/z/{n}.{tag}.pkl"; fo = f"out/t2/z/{n}.flip.pkl"
    if os.path.exists(o): continue
    t0 = time.time()
    if os.path.exists(fo): A, f, k = pickle.load(open(fo, "rb"))
    else: I = find.load(n); A = find.hits(net, I); f = find.flippers(A, len(I)); k = len(I); pickle.dump((A, f, k), open(fo, "wb"))
    ball2.FL[n] = f; gate.R[n] = (None, A); Z = ball2.detect(n, bn, .08)
    if Z is None: print(n, k, "frames, NO FLIPPER PAIR", len(f), flush=True); pickle.dump(None, open(o, "wb")); continue
    Z["T"] = ball2.link([q for q in Z["D"] if q[3] > .15], Z["L"], Z["n"]); pickle.dump(Z, open(o, "wb"))
    s = lambda t: 100*len({q[0] for q in Z["D"] if q[3] > t})/max(1, Z["n"])
    print(f"{n} {Z['n']}f flippers {len(f)} L {Z['L']:.0f} box {Z['box']} ball in {s(.3):.0f}% of frames, {s(.08):.0f}% at low threshold, tracks {len(Z['T'])}, {time.time()-t0:.0f}s", flush=True)
