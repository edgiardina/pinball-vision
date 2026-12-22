"""Export the flipper net to ONNX and time it. No network access needed at run time."""
import torch, numpy as np, time, onnxruntime as ort, os
from net import Net
m = Net(False).eval(); m.load_state_dict(torch.load("out/r3/net_all.pt", map_location="cpu")); x = torch.rand(1, 3, 544, 960)
torch.onnx.export(m, x, "out/flippers.onnx", input_names=["x"], output_names=["y"], opset_version=17, dynamo=False)
print("model file MB", round(os.path.getsize("out/flippers.onnx")/1e6, 1))
def t(f, n):
    for _ in range(5): f()
    q = []
    for _ in range(n): a = time.perf_counter(); f(); q.append((time.perf_counter()-a)*1000)
    return f"median {np.median(q):.1f} ms, p95 {np.percentile(q, 95):.1f} ms"
for th in (2, 4):
    o = ort.SessionOptions(); o.intra_op_num_threads = th; s = ort.InferenceSession("out/flippers.onnx", o, providers=["CPUExecutionProvider"]); v = x.numpy()
    y = s.run(None, {"x": v})[0]; print(f"CPU {th} threads:", t(lambda: s.run(None, {"x": v}), 25))
print("ONNX matches PyTorch, max diff", float(np.abs(y-m(x).detach().numpy()).max()))
g = m.cuda().half(); g.m, g.v = g.m.half(), g.v.half(); z = x.cuda().half()
def f():
    with torch.no_grad(): g(z)
    torch.cuda.synchronize()
print("GPU (3080 Ti):", t(f, 100))
