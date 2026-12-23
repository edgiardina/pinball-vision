"""Second batch: other tournaments, one or two sections per video. Goes to new/ until I've checked that no test game is in it."""
import fetch
from concurrent.futures import ThreadPoolExecutor
# YouTube started asking for a sign-in, so these are all Twitch recordings.
V = {"wbfin": (2957681753, 30804, (8, 20, 32, 44, 56, 68, 80, 92)), "wbqual": (2956752092, 47248, (6, 15, 24, 33, 42, 51, 60, 69, 78, 87)), "wbclas": (2956156023, 18580, (12, 28, 44, 60, 76, 92)), "slfin": (2923311471, 27020, (10, 26, 42, 58, 74, 90)), "slcard": (2922449040, 45176, (10, 24, 38, 52, 66, 80, 94)),
     "slq2": (2921553355, 15528, (20, 45, 70, 92)), "palate2": (2961484163, 7360, (25, 55, 85)), "palate1": (2959706697, 13490, (15, 35, 55, 75, 92)), "wmpl": (2956871947, 20445, (10, 30, 50, 70, 88))}
J = [("new", f"{k}_{p}", f"https://www.twitch.tv/videos/{i}", n*p/100) for k, (i, n, P) in V.items() for p in P]
with ThreadPoolExecutor(3) as ex:
    for n, r in ex.map(fetch.get, J): print(n, r, flush=True)
print("FETCH-DONE", flush=True)
