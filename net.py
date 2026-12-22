"""Flipper detector: pivot heatmap plus a pivot-to-tip vector, at a quarter of 960x540."""
import torch, torch.nn as nn, torch.nn.functional as F, torchvision
class Net(nn.Module):
    def __init__(s, pre=True):
        super().__init__(); r = torchvision.models.resnet18(weights="IMAGENET1K_V1" if pre else None)
        s.a = nn.Sequential(r.conv1, r.bn1, r.relu); s.b = nn.Sequential(r.maxpool, r.layer1); s.c, s.d, s.e = r.layer2, r.layer3, r.layer4
        cv = lambda i, o: nn.Sequential(nn.Conv2d(i, o, 3, padding=1, bias=False), nn.BatchNorm2d(o), nn.ReLU())
        s.u3, s.u2, s.u1 = cv(768, 192), cv(320, 96), cv(160, 64); s.head = nn.Sequential(cv(64, 64), nn.Conv2d(64, 3, 1)); s.head[1].bias.data[0] = -4.
        s.register_buffer("m", torch.tensor([.485,.456,.406])[None,:,None,None]); s.register_buffer("v", torch.tensor([.229,.224,.225])[None,:,None,None])
    def forward(s, x):
        up = lambda t, o: F.interpolate(t, size=o.shape[2:], mode="bilinear", align_corners=False)
        b = s.b(s.a((x-s.m)/s.v)); c = s.c(b); d = s.d(c); e = s.e(d)
        d = s.u3(torch.cat([up(e, d), d], 1)); c = s.u2(torch.cat([up(d, c), c], 1)); return s.head(s.u1(torch.cat([up(c, b), b], 1)))
def decode(o, thr=.3, top=12):
    """List of (score, px, py, tipx, tipy) per image, in input pixels."""
    h = o[:, 0].sigmoid(); pk = (F.max_pool2d(h[:, None], 7, 1, 3)[:, 0] == h) & (h > thr); R = []
    for b in range(len(o)):
        y, x = pk[b].nonzero(as_tuple=True); q = h[b, y, x]; k = q.argsort(descending=True)[:top]; y, x, q = y[k], x[k], q[k]; v = o[b, 1:, y, x]*40
        R.append(torch.stack([q, x*4+2., y*4+2., x*4+2.+v[0], y*4+2.+v[1]], 1).float().cpu().numpy())
    return R
