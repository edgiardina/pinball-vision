"""Download short sections of public streams for training (train/) and for the blind test (test/). Test games are fixed up front and never trained on."""
import subprocess, os, sys, time
from concurrent.futures import ThreadPoolExecutor
PY = "C:/Python312/python.exe"; OUT = "D:/pinball-vision-training/"; SECS = 90
Y = {"papa23main": ("G6GeKSgEe5w", 32444), "summermain": ("pFwiTskj3V4", 19020), "summerfin": ("BQWOqzV8PM4", 5118), "summerstrk": ("wBdx-YTA8vo", 25901), "chopper": ("X3Bmx8iXBPM", 18982), "choptop16": ("KVzIyQA96qo", 28049), "steelcity": ("7dWImLFpRBE", 34791), "wipt": ("5CqfsgdJTTs", 12611)}
YT = {"papa23main": (22, 36, 50), "summermain": (8, 22, 36, 50, 64, 78, 92), "summerfin": (8, 36, 64, 92), "summerstrk": (36, 50, 78, 92), "chopper": (8, 64), "choptop16": (8, 22, 50, 78), "steelcity": (8, 22, 36, 50, 64, 78), "wipt": (22, 36, 64, 78)}
YB = {"papa23main": (64, 78), "summerstrk": (22,)}                     # TNA, Sonic, White Water
T = {"acdc": ("2948305268", 3902), "foo": ("2939582040", 5060), "kong": ("2931710733", 2705), "starwars": ("2918703078", 2873), "congo": ("2966090454", 13270), "xmen": ("2953182110", 20330), "avengers": ("2939680151", 17430)}
TB = {"fallout": ("2927028146", 4182), "potter": ("2946518738", 10530)}
J = [("train", f"{k}_{p}", f"https://www.youtube.com/watch?v={Y[k][0]}", Y[k][1]*p/100) for k, P in YT.items() for p in P] + [("test", f"{k}_{p}", f"https://www.youtube.com/watch?v={Y[k][0]}", Y[k][1]*p/100) for k, P in YB.items() for p in P]
J += [(d, f"{k}_{p}", f"https://www.twitch.tv/videos/{v}", n*p/100) for d, S in (("train", T), ("test", TB)) for k, (v, n) in S.items() for p in (35, 65)]
def get(j):
    d, n, u, t = j; p = f"{OUT}{d}/{n}.mkv"
    if os.path.exists(p): return n, "have"
    t0 = time.time(); r = subprocess.run([PY, "-m", "yt_dlp", "--no-warnings", "--no-progress", "-q", "-f", "bv*[height<=1080][fps>40]/bv*[height<=1080]/b", "--download-sections", f"*{int(t)}-{int(t)+SECS}", "--remux-video", "mkv", "-o", f"{OUT}{d}/{n}.%(ext)s", u], capture_output=True, text=True)
    return n, f"{os.path.getsize(p)/2**20:.0f} MB in {time.time()-t0:.0f}s" if os.path.exists(p) else "FAILED "+r.stderr[-160:].strip()
if __name__ == "__main__":
    with ThreadPoolExecutor(5) as ex:
        for n, r in ex.map(get, J): print(n, r, flush=True)
