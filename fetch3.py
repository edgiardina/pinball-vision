"""Third batch: recordings and time ranges not used before. blind/ is a fresh test set, fixed before any model sees it. new3/ still needs a check that no test game is in it."""
import fetch
from concurrent.futures import ThreadPoolExecutor
B = {"winch": (2928164890, 11532, (20, 45, 70)), "addams": (2927040627, 8960, (20, 50, 80)), "fruit": (2965380743, 5706, (30, 65)), "burd": (2966103380, 15273, (15, 40, 65, 90))}
V = {"wbfin": (2957681753, 30804, (14, 26, 38, 50, 62, 74, 86)), "wbqual": (2956752092, 47248, (10, 19, 28, 37, 46, 55, 64, 73, 82, 92)), "wbclas": (2956156023, 18580, (20, 36, 52, 68, 84)),
     "slfin": (2923311471, 27020, (18, 34, 50, 66, 82)), "slcard": (2922449040, 45176, (17, 31, 45, 59, 73, 87)), "slq2": (2921553355, 15528, (32, 57, 81)), "slq1": (2920808718, 5081, (20, 50, 80)),
     "tour1": (2918773004, 9408, (12, 24, 36, 48, 60, 72, 84, 94)), "tour2": (2925290544, 7210, (14, 28, 42, 56, 70, 84)), "wmpl": (2956871947, 20445, (20, 40, 60, 80)),
     "kongpro": (2943658961, 8407, (30, 70)), "tform": (2912435784, 4220, (35, 70)), "nocomment": (2948526711, 4880, (30, 70)), "fishtales": (2966090454, 13270, (50, 80, 92))}
J = [(d, f"{k}_{p}", f"https://www.twitch.tv/videos/{i}", n*p/100) for d, S in (("blind", B), ("new3", V)) for k, (i, n, P) in S.items() for p in P]
if __name__ == "__main__":
    import os
    for d in ("blind", "new3"): os.makedirs(fetch.OUT+d, exist_ok=True)
    with ThreadPoolExecutor(3) as ex:
        for n, r in ex.map(fetch.get, J): print(n, r, flush=True)
    print("FETCH-DONE", len(J), flush=True)
