"""How steadily does a stream deliver video? Prints how far behind real time packets arrive. python gaps.py SECONDS ffmpeg-input-args..."""
import subprocess, sys, time
s = float(sys.argv[1]); p = subprocess.Popen(["ffmpeg", "-v", "error", *sys.argv[2:], "-map", "0:v:0", "-c", "copy", "-f", "framecrc", "-flush_packets", "1", "-"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
t0 = None; buf = 0; stalls = []; last = None; n = 0; tb = 1/90000
for l in p.stdout:
    if l.startswith("#tb 0:"): a, b = l.split(":")[1].strip().split("/"); tb = int(a)/int(b)
    if l.startswith("#"): continue
    now = time.time(); pts = int(l.split(",")[1])*tb; n += 1
    if t0 is None: t0 = now; p0 = pts; off = 0.
    late = (now-t0)-(pts-p0)-off        # a player with no reserve freezes whenever a packet is later than any before it
    if late > .1: stalls.append((round(now-t0, 1), round(late, 2))); off += late
    if last and now-last > .5: buf = max(buf, now-last)
    last = now
    if now-t0 > s: break
p.kill(); print(n, "packets, freezes with no reserve:", len(stalls), stalls[:10], "longest gap between packets %.1fs" % buf)
