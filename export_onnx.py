"""Write both networks as ONNX with free height and width, and time them on any-vendor GPU (DirectML) if it's installed."""
import torch, numpy as np, onnxruntime as ort, os
from net import Net
from ball_train import BallNet
os.makedirs("plugin/data", exist_ok=True)
for name, cls, ck, ch, hw in (("flippers", Net, "out/r3/net_all.pt", 3, (544, 960)), ("ball", BallNet, "out/b1/ball_all.pt", 5, (416, 480))):
    m = cls(False).eval(); m.load_state_dict(torch.load(ck, map_location="cpu"), strict=False); x = torch.rand(1, ch, *hw); f = f"plugin/data/{name}.onnx"
    if name == "ball": sd = torch.load(ck, map_location="cpu"); m.m = sd.get("m", m.m); m.v = sd.get("v", m.v)
    class W(torch.nn.Module):
        def __init__(s): super().__init__(); s.n = m
        def forward(s, x):
            y = s.n(x); h = y[:, :1].sigmoid(); pk = (torch.nn.functional.max_pool2d(h, 7, 1, 3) == h).float()*h     # peaks only, so the plugin has little to do
            return torch.cat([pk, y[:, 1:]], 1)
    w = W().eval(); torch.onnx.export(w, x, f, input_names=["x"], output_names=["y"], opset_version=17, dynamo=False, dynamic_axes={"x": {2: "h", 3: "w"}, "y": {2: "h4", 3: "w4"}})
    y = ort.InferenceSession(f, providers=["CPUExecutionProvider"]).run(None, {"x": x.numpy()})[0]; print(name, os.path.getsize(f)//2**20, "MB, out", y.shape, "diff", float(np.abs(y-w(x).detach().numpy()).max()))
