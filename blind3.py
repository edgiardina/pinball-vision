"""Run the frozen flipper finder on the public clips. Only file paths differ from the frozen code."""
import sys, os, glob, pickle, labels
labels.path = lambda n: f"data_blind/{n}.mkv"
import find, torch, cv2, numpy as np
from net import Net
find.path = labels.path
net = Net(False).cuda().eval(); net.load_state_dict(torch.load("out/frozen3/net_all.pt")); part, k = sys.argv[1], int(sys.argv[2])
N = [os.path.basename(p)[:-4] for p in sorted(glob.glob("data_blind/b_*.mkv"))]
N = [n for i, n in enumerate(N) if i % 2 == k and not os.path.exists(f"out/blind3/{n}.pkl")]
for n in N:
    I = find.load(n); A = find.hits(net, I); f = find.flippers(A, len(I)); pickle.dump((A, f, len(I)), open(f"out/blind3/{n}.pkl", "wb"))
    print(n, len(I), " ".join("(%d,%d %df s%.2f%s)" % (*x["p"], x["n"], x["score"], "" if x["moves"] else " still") for x in f), flush=True); S = []
    for t in np.linspace(.08, .92, 4):
        im = I[int(t*len(I))][..., ::-1].copy()
        for x in f:
            for a in x["a"]: cv2.line(im, tuple(np.int32(x["p"])), tuple(np.int32(x["p"]+x["L"]*np.array([np.cos(a), np.sin(a)]))), (0,255,0), 2)
            cv2.circle(im, tuple(np.int32(x["p"])), 5, (255,0,255) if x["moves"] else (0,0,255), 2)
        S.append(cv2.resize(im, (480, 270), interpolation=cv2.INTER_AREA))
    r = np.hstack(S); cv2.putText(r, n, (6, 22), 0, .7, (0,0,0), 5); cv2.putText(r, n, (6, 22), 0, .7, (0,255,255), 2); cv2.imwrite(f"out/blind3/{n}.jpg", r)
