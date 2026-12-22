"""Run the plugin inside a separate portable OBS: play a clip, record the scene, report the log. python testobs.py CLIP SECONDS"""
import sys, os, json, shutil, subprocess, time, glob
live = sys.argv[1].startswith(("http", "udp")); clip, secs = sys.argv[1] if live else os.path.abspath(sys.argv[1]), int(sys.argv[2]); T = os.path.abspath("testobs"); C = T+"/config/obs-studio"; P = T+"/plugins/pinball-vision"; D = P+"/data"
shutil.rmtree(P, ignore_errors=True); shutil.copytree("dist/pinball-vision", P)      # exactly what gets installed
rec = os.path.abspath("testobs/rec"); shutil.rmtree(rec, ignore_errors=True); os.makedirs(rec); [os.remove(p) for p in glob.glob(C+"/logs/*")]
os.makedirs(C+"/basic/profiles/Test", exist_ok=True); os.makedirs(C+"/basic/scenes", exist_ok=True)
for n in ("global.ini", "user.ini"): open(f"{C}/{n}", "w").write("[General]\nFirstRun=true\nEnableAutoUpdates=false\nLastVersion=553648131\n[Basic]\nProfile=Test\nProfileDir=Test\nSceneCollection=Test\nSceneCollectionFile=Test\nConfigOnNewProfile=false\n[BasicWindow]\nSysTrayEnabled=true\n")
open(C+"/basic/profiles/Test/basic.ini", "w").write(f"[General]\nName=Test\n[Output]\nMode=Simple\n[SimpleOutput]\nFilePath={rec.replace(chr(92), '/')}\nRecFormat2=mkv\nRecQuality=Small\nRecEncoder=x264\nStreamEncoder=x264\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1280\nOutputCY=720\nFPSType=0\nFPSCommon=60\n")
src = lambda n, i, s, **k: dict(name=n, id=i, versioned_id=k.pop("v", i), uuid=f"00000000-0000-4000-8000-{abs(hash(n)) % 10**12:012d}", settings=s, enabled=True, volume=1.0, **k)
clipsrc = src("Playfield", "ffmpeg_source", dict(input=clip, is_local_file=False, hw_decode=True, reconnect_delay_sec=5) if live else dict(local_file=clip.replace("\\", "/"), is_local_file=True, looping=False), filters=[src("Pinball Vision", "pinball_vision_filter", {})]); clipsrc["muted"] = True
over = src("Pinball stats", "browser_source", dict(is_local_file=True, local_file=(D+"/overlay.html").replace("\\", "/"), width=460, height=500)); txt = src("pinball.drain_center_pct", "text_gdiplus", dict(text="?", font=dict(face="Arial", size=64, style="", flags=0)), v="text_gdiplus_v3")
item = lambda s, i, x, y, b=None: dict(name=s["name"], source_uuid=s["uuid"], id=i, visible=True, pos=dict(x=x, y=y), scale=dict(x=1.0, y=1.0), align=5, bounds_type=2 if b else 0, bounds_align=0, bounds=dict(x=b[0], y=b[1]) if b else dict(x=0., y=0.))
scene = src("Scene", "scene", dict(id_counter=4, custom_size=False, items=[item(clipsrc, 1, 0., 0., (1920., 1080.)), item(over, 2, 20., 570.), item(txt, 3, 1500., 960.)]))
json.dump(dict(name="Test", current_scene="Scene", current_program_scene="Scene", scene_order=[dict(name="Scene")], sources=[clipsrc, over, txt, scene], groups=[], transitions=[], quick_transitions=[], current_transition="Fade", transition_duration=300), open(C+"/basic/scenes/Test.json", "w"))
if secs == 0:      # just open it and leave it running
    p = subprocess.Popen([T+"/bin/64bit/obs64.exe", "--portable", "--multi", "--disable-updater", "--disable-shutdown-check"], cwd=T+"/bin/64bit", creationflags=subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP, close_fds=True, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print("opened, pid", p.pid); sys.exit()
p = subprocess.Popen([T+"/bin/64bit/obs64.exe", "--portable", "--multi", "--startrecording", "--minimize-to-tray", "--disable-updater", "--disable-shutdown-check"], cwd=T+"/bin/64bit")
time.sleep(secs); alive = p.poll() is None; p.terminate(); print("still running at the end:", alive, "pid", p.pid)
for l in open(max(glob.glob(C+"/logs/*"), key=os.path.getmtime), encoding="utf-8", errors="replace"):
    if any(k in l.lower() for k in ("pinball-vision]", "lagged", "skipped", "recording start")): print(l.rstrip()[:420])
print(glob.glob(rec+"/*"))
