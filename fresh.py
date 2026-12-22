"""Second blind set: footage never opened before. Longer clips, fixed positions."""
import clips
from clips import N, cut
from concurrent.futures import ThreadPoolExecutor
NEW = {**{f"pint17_{i}": (f"2017 Pintastic*/Pintastic-{i}.mp4", .5) for i in range(1, 8)}, "nepl2": ("NEPL*/*- 2.mp4", .5), "nepl3": ("NEPL*/*Tiebreak.mp4", .3), "ifpa2015": ("IFPA 2015*", .4),
 "nycq_satin": (N+"Quarterfinals - Satin*", .5), "nycs_monaco": (N+"Semifinals - Monaco*", .5), "provmonthly": ("Providence*", .5),
 "x2023_a": ("2023 NYC*", .10), "x2023_b": ("2023 NYC*", .82), "xmain_a": ("2024 Port*/*Main*", .12), "xmain_b": ("2024 Port*/*Main*", .85), "xclassics": ("2024 Port*/*Classics*", .15),
 "xopen_a": ("2024 North*/North*", .15), "xopen_b": ("2024 North*/North*", .80), "xback_a": ("*BackhandPinball*", .15), "xback_b": ("*BackhandPinball*", .80), "xclash": ("2026 Clash*/Clash*Finals*", .85), "xbattle": ("2026 Clash*/Clash*Battle*", .85)}
if __name__ == "__main__":
    with ThreadPoolExecutor(4) as ex:
        for r in ex.map(cut, [("new_"+k, p, f, 160) for k, (p, f) in NEW.items()]): print(*r)
