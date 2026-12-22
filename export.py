"""Write training frames plus flipper labels for the clips whose automatic labels were checked by eye."""
import os, pickle, cv2, numpy as np
from concurrent.futures import ProcessPoolExecutor
from labels import arms_of, path
# clip -> game, so one game never appears on both sides of a split
GOOD = {"asteroid_35":"asteroid","asteroid_60":"asteroid","clash_battle_60":"charlies","clash_finals_35":"pulp","clash_finals_60":"demoman","dnd_35":"dnd","dnd_60":"dnd","dolly":"dolly",
 "globetrotters_35":"globe","winter_classics_60":"globe","ironman_60":"ironman","nascar_35":"nascar","nascar_60":"nascar","new_nepl3":"coney","new_pint17_1":"ebd","new_pint17_3":"ebd","new_pint17_5":"ebd",
 "new_x2023_b":"x2023b","new_xclash":"rickmorty","new_xclassics":"frontier","new_xopen_a":"24","nyc_wizard_35":"wizard","nyc_wizard_60":"wizard","pinburgh_35":"pinburgh","pinburgh_60":"pinburgh",
 "silverball_35":"pinbot","silverball_60":"pinbot","sinbad":"sinbad","summer_backhand_35":"diner","summer_open_35":"lethal","tron_35":"tron","tron_60":"tron","winter_classics_35":"jacks"}
def one(n, k=70):
    cv2.setNumThreads(1); A = arms_of(n); rng = np.random.default_rng(0); m = min(len(a["st"]) for a in A)
    ok = np.all([a["sure"][:m] for a in A], 0); ok[:60] = False; code = sum((a["st"][:m].astype(int) << i) for i, a in enumerate(A))
    pick = []
    for c in np.unique(code[ok]):
        f = np.flatnonzero(ok & (code == c)); pick += list(rng.choice(f, min(len(f), int(np.ceil(k/len(np.unique(code[ok]))))), replace=False))
    want = sorted(set(pick)); c = cv2.VideoCapture(path(n)); fps = c.get(5); out = []; i = -1; im = None
    for f in want:
        j = int(round(f/60*fps))
        while i < j:
            if not c.grab(): break
            i += 1
        g, im = c.retrieve()
        if not g: break
        P = np.array([[*a["p"], *(a["up"] if a["st"][f] else a["rest"]), a["st"][f]] for a in A], np.float32)
        out.append((cv2.imencode(".jpg", cv2.resize(im, (960, 540), interpolation=cv2.INTER_AREA), [1, 95])[1], P))
    return n, out
if __name__ == "__main__":
    with ProcessPoolExecutor(8) as ex: D = {n: (GOOD[n], o) for n, o in ex.map(one, GOOD)}
    pickle.dump(D, open("out/train.pkl", "wb")); print({n: len(o) for n, (g, o) in D.items()}, sum(len(o) for g, o in D.values()), "frames,", len(set(GOOD.values())), "games")
