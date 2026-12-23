"""Score a ball model on the hand-marked frames of the second blind set. python t3_score.py TAG [threshold...]"""
import sys, pickle, numpy as np
tag = sys.argv[1]; TH = [float(t) for t in sys.argv[2:]] or [.2, .3, .4, .5]
F = pickle.load(open("out/t3/mark/frames.pk", "rb")); M = {}
# No play in these clips or frames, or a misread flipper box. Decided before any scoring.
F = {n: (b, [f for f in fr if not (n == "burd_15" and f < 1400 or n == "burd_90" and f > 4000)]) for n, (b, fr) in F.items() if n not in ("addams_50", "winch_70")}
for l in open("out/t3/marks.txt"):
    n, f, *p = l.split(); M[n, int(f)] = [(q[0] == "?", *map(float, q.strip("?").split(","))) for q in p]
for th in TH:
    T = np.zeros(4, int); miss = []; out = []
    for n, (box, fr) in F.items():
        Z = pickle.load(open(f"out/t2/z/{n}.{tag}.pkl", "rb")); L = Z["L"]; D = {}; r = np.zeros(4, int); assert tuple(Z["box"]) == tuple(box), n
        for q in Z["D"]:
            if q[3] >= th: D.setdefault(int(q[0]), []).append(((q[1]-box[0])*400/box[2], (q[2]-box[1])*400/box[3]))
        R = .35*L*400/box[2]
        for f in fr:
            d = D.get(f, []); m = M.get((n, f), []); used = set()
            for amb, x, y in m:
                k = [i for i, p in enumerate(d) if np.hypot(p[0]-x, p[1]-y) < (1.6*R if not amb else 2*R)]; used |= set(k)
                if not amb: r[0] += bool(k); r[1] += 1; k or miss.append((n, f))
            e = len(d)-len(used); r[2] += e; r[3] += e > 0
        T += r; out.append(f"{n} {r[0]}/{r[1]} +{r[2]}")
    print(f"{tag} at {th}: found {T[0]}/{T[1]} ({100*T[0]/T[1]:.0f}%), false hits {T[2]} in {T[3]} of {sum(len(v[1]) for v in F.values())} frames | "+", ".join(out))
    if len(TH) == 1: print("missed", miss)
