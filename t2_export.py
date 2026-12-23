"""Write a ball net as ONNX. python t2_export.py NET.pt OUT.onnx"""
import sys, torch, numpy as np, onnxruntime as ort
from ball_train import BallNet
m = BallNet(False).eval(); sd = torch.load(sys.argv[1], map_location="cpu"); m.load_state_dict(sd, strict=False); m.m = sd.get("m", m.m); m.v = sd.get("v", m.v); x = torch.rand(1, 5, 416, 480)
class W(torch.nn.Module):
    def __init__(s): super().__init__(); s.n = m
    def forward(s, x): h = s.n(x)[:, :1].sigmoid(); return (torch.nn.functional.max_pool2d(h, 7, 1, 3) == h).float()*h     # peaks only, so the plugin has little to do
w = W().eval(); torch.onnx.export(w, x, sys.argv[2], input_names=["x"], output_names=["y"], opset_version=17, dynamo=False, dynamic_axes={"x": {2: "h", 3: "w"}, "y": {2: "h4", 3: "w4"}})
y = ort.InferenceSession(sys.argv[2], providers=["CPUExecutionProvider"]).run(None, {"x": x.numpy()})[0]; print(y.shape, "diff", float(np.abs(y-w(x).detach().numpy()).max()))
