"""Cut short stream-copies of the source videos. Sources are only opened for reading."""
import subprocess, pathlib, json
from concurrent.futures import ThreadPoolExecutor
SRC = pathlib.Path("Z:/Videos/Home Movies/Pinball"); T = "2026 Transformers Launch Part - WMPC/"; N = "2019 NYC Pinball Championships/NYC Pinball Championships - "
DEV = {"sinbad": (T+"Sinbad*", 200, 150), "dolly": (T+"Dolly*", 330, 150), "transformers": (T+"Transformers -*", 430, 150)}
TEST = {"dnd": T+"Dungeons*", "nascar": T+"Nascar*", "pokemon": T+"Pokemon*", "clash_finals": "2026 Clash*/Clash*Finals*", "clash_battle": "2026 Clash*/Clash*Battle*",
 "pinburgh": "PINBURGH*", "globetrotters": "2025-05-25*", "winter_classics": "2024 Port*/*Classics*", "winter_main": "2024 Port*/*Main*", "summer_open": "2024 North*/North*",
 "summer_backhand": "*BackhandPinball*", "nepl1": "NEPL*/*- 1.mp4", "nyc_monaco": N+"Quarterfinals - Monaco*", "nyc_satin": N+"Semifinals - Satin*", "nyc_argosy": N+"Semifinals - Argosy*",
 "nyc_wizard": N+"Ed*Wizard*", "nyc2023": "2023 NYC*", "paragon": "Pin-Masters*", "tron": "IFPA NACS*TRON*", "ironman": "IFPA NACS*Iron*", "silverball": "Pintastic Silver*", "asteroid": "2026-08-07*"}
def cut(j):
    name, pat, t, d = j; src = next(p for p in SRC.glob(pat) if p.suffix == ".mp4")
    if t < 1: t *= float(subprocess.check_output(["ffprobe","-v","error","-show_entries","format=duration","-of","csv=p=0",str(src)]))
    dst = f"{'data_new' if name.startswith('new_') else 'data'}/{name}.mkv"
    r = subprocess.run(["ffmpeg","-v","error","-ss",f"{t:.2f}","-i",str(src),"-t",str(d),"-map","0:v:0","-c","copy","-y",dst], capture_output=True, text=True)
    return name, src.name[:50], round(t), pathlib.Path(dst).stat().st_size//2**20, r.returncode
JOBS = lambda: [(k, *v) for k, v in DEV.items()]+[(f"{k}_{int(f*100)}", p, f, 80) for k, p in TEST.items() for f in (.35, .60)]
if __name__ == "__main__":
  with ThreadPoolExecutor(6) as ex:
    for r in ex.map(cut, JOBS()): print(*r)
