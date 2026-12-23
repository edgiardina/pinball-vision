"""Move the pictures out of the pickles into one flat file, so training reads them from disk and needs little memory. python t2_pack.py OUT in.pkl..."""
import sys, pickle, gc
D = {}; o = 0
with open(sys.argv[1]+".bin", "wb") as f:
    for p in sys.argv[2:]:
        for n, S in pickle.load(open(p, "rb")).items():
            D[n] = []
            for J, P, X, L in S:
                K = []
                for j in J: b = j.tobytes(); f.write(b); K.append((o, len(b))); o += len(b)
                D[n].append((K, P, X, L))
        gc.collect()
pickle.dump(D, open(sys.argv[1]+".idx", "wb")); print(len(D), "clips", sum(map(len, D.values())), "examples", o//2**20, "MB")
