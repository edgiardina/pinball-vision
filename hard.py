"""Run the fold models on clips that supplied no training labels. Uses a fold that never saw the game."""
import cv2, numpy as np, torch, torch.nn.functional as F, pickle
from net import Net, decode
from labels import path
G = sorted({g for g, _ in pickle.load(open("out/train.pkl", "rb")).values()})
H = {"nepl1_35":None,"nepl1_60":None,"new_nepl2":None,"pokemon_35":None,"pokemon_60":None,"nyc_monaco_35":None,"new_nycs_monaco":None,"nyc_argosy_60":None,"new_xmain_b":None,"new_xmain_a":None,"nyc2023_35":None,"nyc2023_60":"demoman","new_xbattle":"24","new_xback_a":None,
 "nyc_satin_35":None,"new_nycq_satin":None,"paragon_35":None,"ironman_35":"ironman","transformers":None,"winter_main_35":None,"new_provmonthly":None}
N = {}; R = []
for n, g in H.items():
    k = G.index(g) % 4 if g else 0
    if k not in N: N[k] = Net(False).cuda().eval(); N[k].load_state_dict(torch.load(f"out/net_{k}.pt"))
    c = cv2.VideoCapture(path(n)); T = c.get(7)/c.get(5); I = []
    for t in (.12, .3, .5, .95):
        c.set(0, t*T*1000); ok, f = c.read(); I.append(cv2.resize(f, (960, 540), interpolation=cv2.INTER_AREA))
    x = F.pad(torch.from_numpy(np.stack([i[:, :, ::-1].transpose(2, 0, 1) for i in I])).cuda().float()/255, (0, 0, 0, 4))
    with torch.no_grad(), torch.autocast("cuda"): Z = decode(N[k](x).float())
    allp = np.concatenate([z for z in Z]) if any(len(z) for z in Z) else np.zeros((1, 5)); cx = int(np.clip(np.median(allp[:, 1])-150, 0, 660)) if allp[:, 0].max() else 330; row = []
    for i, z in zip(I, Z):
        im = cv2.convertScaleAbs(i, alpha=1.3, beta=15)
        for q in z: cv2.line(im, tuple(np.int32(q[1:3])), tuple(np.int32(q[3:5])), (0,255,0), 2); cv2.circle(im, tuple(np.int32(q[1:3])), 4, (255,0,255), 2); cv2.putText(im, f"{q[0]:.1f}", tuple(np.int32(q[1:3])+[-10, -8]), 0, .4, (0,255,255), 1)
        row.append(im[200:540, cx:cx+300])
    r = np.hstack(row); cv2.putText(r, n, (5, 20), 0, .7, (0,0,0), 4); cv2.putText(r, n, (5, 20), 0, .7, (0,255,0), 2); R.append(r)
for j in range(0, 21, 7): cv2.imwrite(f"out/hard{j//7}.jpg", np.vstack(R[j:j+7]))
