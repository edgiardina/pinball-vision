"""The first training set only labelled moving balls, so a held ball counted as background. Leave out anything a newer net thinks is a ball there. python t2_oldfix.py NET OUT"""
import sys, pickle, cv2, numpy as np, torch
from ball_train import BallNet, peaks
D = pickle.load(open("out/balltrain.pkl", "rb")); net = BallNet(False).cuda().eval(); net.load_state_dict(torch.load(sys.argv[1])); A = [(n, i) for n, o in D.items() for i in range(len(o))]; c = 0; S = []; seen = {}; cnt = {}
from concurrent.futures import ThreadPoolExecutor
def im(a):
    J, P, X, L = D[a[0]][a[1]]; q = [cv2.imdecode(j, 1) for j in J]; m = np.dstack([q[0][..., ::-1], cv2.cvtColor(q[1], 6), cv2.cvtColor(q[2], 6)]); s = 58/L
    m = np.dstack([cv2.resize(m[..., :3], None, fx=s, fy=s), cv2.resize(m[..., 3:], None, fx=s, fy=s)])[:544, :544]; u = np.zeros((544, 544, 5), np.uint8); u[:m.shape[0], :m.shape[1]] = m; return u
with ThreadPoolExecutor(6) as ex:
    for i in range(0, len(A), 32):
        b = A[i:i+32]
        with torch.no_grad(), torch.autocast("cuda"): Z = peaks(net(torch.from_numpy(np.stack(list(ex.map(im, b)))).cuda().permute(0, 3, 1, 2).float()/255).float(), .35)
        for (n, j), d in zip(b, Z):
            J, P, X, L = D[n][j]; q = d[:, 1:]*L/58; K = np.vstack([P, X]); e = np.array([p for p in q if not len(K) or np.hypot(*(K-p).T).min() > .3*L], np.float32).reshape(-1, 2); c += len(e); cnt[n] = cnt.get(n, 0)+len(e); D[n][j] = (J, P, np.vstack([X, e]).astype(np.float32), L)
            if len(e) and seen.get(n, 0) < 2 and not seen.update({n: seen.get(n, 0)+1}): m = cv2.copyMakeBorder(cv2.imdecode(J[0], 1), 60, 60, 60, 60, cv2.BORDER_CONSTANT); x, y = (e[0]+60).astype(int); S.append(cv2.resize(m[y-44:y+44, x-44:x+44], (120, 120)))
pickle.dump(D, open(sys.argv[2], "wb")); print(c, "extra spots left out of", len(A)); print({k: v for k, v in cnt.items() if v}); cv2.imwrite("out/t2/oldfix.jpg", np.vstack([np.hstack(S[i:i+12]) for i in range(0, len(S)//12*12, 12)]))
