"""Final model on the two games kept out of all training."""
import cv2, numpy as np, torch, torch.nn.functional as F
from net import Net, decode
from labels import path
m = Net(False).cuda().eval(); m.load_state_dict(torch.load("out/r2/net_all.pt")); R = []
for n in ("new_xmain_a", "new_xmain_b"):
    c = cv2.VideoCapture(path(n)); T = c.get(7)/c.get(5); I = []
    for t in np.linspace(.04, .96, 24):
        c.set(0, t*T*1000); ok, f = c.read()
        if ok: I.append(cv2.resize(f, (960, 540), interpolation=cv2.INTER_AREA))
    Z = []
    for i in range(0, len(I), 6):
        x = F.pad(torch.from_numpy(np.stack([q[:, :, ::-1].transpose(2, 0, 1) for q in I[i:i+6]])).cuda().float()/255, (0, 0, 0, 4))
        with torch.no_grad(), torch.autocast("cuda"): Z += decode(m(x).float())
    print(n, "frames", len(I), "hits per frame", [len(z) for z in Z]); row = []
    for im, z in list(zip(I, Z))[::3]:
        for q in z: cv2.line(im, tuple(np.int32(q[1:3])), tuple(np.int32(q[3:5])), (0,255,0), 2); cv2.circle(im, tuple(np.int32(q[1:3])), 4, (255,0,255), 2); cv2.putText(im, f"{q[0]:.1f}", tuple(np.int32(q[1:3])+[-10,-8]), 0, .4, (0,255,255), 1)
        row.append(im[220:540, 370:670])
    R += [np.hstack(row[:4]), np.hstack(row[4:8])]
cv2.imwrite("out/held.jpg", np.vstack(R))
