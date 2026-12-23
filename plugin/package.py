"""Collect the plugin into the folder layout OBS expects under ProgramData, and zip it."""
import os, shutil
os.chdir(os.path.dirname(os.path.abspath(__file__))); D = "dist/pinball-vision"; shutil.rmtree("dist", ignore_errors=True)
os.makedirs(D+"/data"); shutil.copy("bin/pinball-vision.dll", D)
for f in ("data/flippers.onnx", "data/ball.onnx", "data/text_find.onnx", "data/text_read.onnx", "data/overlay.html", "data/heatmap.html", "data/text-models-NOTICE.txt", "bin/onnxruntime.dll", "bin/DirectML.dll"): shutil.copy(f, D+"/data")
for f, n in (("../LICENSE", "pinball-vision-LICENSE.txt"), ("deps/ort/LICENSE", "onnxruntime-LICENSE.txt"), ("deps/ort/ThirdPartyNotices.txt", "onnxruntime-ThirdPartyNotices.txt"), ("deps/dml/LICENSE.txt", "DirectML-LICENSE.txt")):
    if os.path.exists(f): shutil.copy(f, D+"/data/"+n)
print(shutil.make_archive("dist/pinball-vision", "zip", "dist", "pinball-vision"), os.path.getsize("dist/pinball-vision.zip")//2**20, "MB", os.listdir(D+"/data"))
import re, subprocess
v = os.environ.get("PV_VERSION", "0.0.0"); assert re.fullmatch(r"\d+\.\d+\.\d+", v), "PV_VERSION must look like 1.2.3"
subprocess.run([os.path.abspath("deps/inno/ISCC.exe"), "/Q", "/DVersion="+v, "installer.iss"], check=True)
print("dist/pinball-vision-setup.exe", v, os.path.getsize("dist/pinball-vision-setup.exe")//2**20, "MB")
