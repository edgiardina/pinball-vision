"""Watch a live Twitch channel in the test OBS with the plugin on. python live.py CHANNEL_URL
Twitch sends video in 2 s pieces and OBS keeps no reserve, so ffmpeg starts a few pieces back and passes it on at a steady pace."""
import subprocess, sys, time
F = subprocess.CREATE_NEW_PROCESS_GROUP | subprocess.CREATE_NO_WINDOW
# Close what an earlier run left behind. Chocolatey's ffmpeg.exe is a launcher, so match on the command line to get the real one too.
subprocess.run(["powershell", "-NoProfile", "-Command", "Get-CimInstance Win32_Process | ? { ($_.Name -eq 'ffmpeg.exe' -and $_.CommandLine -like '*udp://127.0.0.1:5005*') -or ($_.Name -eq 'obs64.exe' -and $_.ExecutablePath -like '*pinball-vision*testobs*') } | % { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }"])
time.sleep(1.5)
u = subprocess.run([sys.executable, "-m", "yt_dlp", "--no-warnings", "-g", "-f", "best", sys.argv[1]], capture_output=True, text=True).stdout.strip()
if not u: sys.exit("channel isn't live")
import glob
ff = (glob.glob("C:/ProgramData/chocolatey/lib/ffmpeg/tools/ffmpeg/bin/ffmpeg.exe") or ["ffmpeg"])[0]
r = subprocess.Popen([ff, "-v", "error", "-re", "-live_start_index", "-8", "-i", u, "-map", "0:v:0", "-map", "0:a:0", "-c", "copy", "-f", "mpegts", "udp://127.0.0.1:5005?pkt_size=1316"], creationflags=F, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=open("../out/live/relay.log", "w"))
print("relay pid", r.pid); time.sleep(1)
subprocess.run([sys.executable, "testobs.py", "udp://127.0.0.1:5005?fifo_size=1000000&overrun_nonfatal=1", "0"])
