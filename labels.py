"""Turn discovery output into per-frame flipper labels: pivot, tip and whether it's raised (960x540)."""
import pickle, numpy as np
def path(n): return f"{'data_new' if n.startswith('new_') else 'data'}/{n}.mkv"
def arms_of(n):
    out = []
    for i, g in enumerate(pickle.load(open(f"out/{n}.final.pkl", "rb"))["B"]):
        for a in g:
            # resting flippers droop, so the lower tip is the rest angle
            r, u = sorted((a["a"], a["b"]), key=lambda k: -np.sin(k)); p = np.array([a["px"], a["py"]], float)
            tip = lambda k: p+a["L"]*np.array([np.cos(k), np.sin(k)])
            sure = (np.abs(a["s"]) > .75) & (np.abs(a["s"]) < 1.3) & (a["r2"] > .8)
            out.append(dict(button=i, p=p, rest=tip(r), up=tip(u), L=a["L"], w=a["w"], st=a["st"], sure=sure))
    return out
