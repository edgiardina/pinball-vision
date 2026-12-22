"""Turn raw text readings into score, player up and ball number. Works one reading at a time, the way it has to run live."""
import re, sys, pickle, numpy as np
NUM = re.compile(r"[\d,.\s:'OoSBIl]+$")
def sub(a, b):
    """True if a is b with a digit or two lost, the usual misread on a flickering display."""
    i = iter(str(b)); return len(str(a)) < len(str(b)) and all(c in i for c in str(a))
class Place:
    """One spot on screen that shows a number."""
    def __init__(s, r, y, h): s.r, s.y, s.h, s.cur, s.cand, s.n, s.up, s.down, s.last, s.seen, s.base, s.dips, s.low = r, y, h, None, None, 0, 0, 0, -1e9, 0, 0, 0, []
    def read(s, v, t):
        """Returns points gained, or None if nothing changed."""
        s.seen += 1
        if v == s.cand: s.n += 1
        else: s.cand, s.n = v, 1
        if s.cur is None:
            if s.n >= 2: s.cur = v; s.base = v
            return None
        if v == s.cur:
            if s.low and s.low[-1] is not None and len(set(s.low)) and any(s.low.count(q) > 1 for q in s.low): s.dips += 1     # went down and came back: not a score
            s.low = []; return None
        if v > s.cur:
            jump = v/max(s.cur, 1); need = 2 if jump < 1.5 or s.cur < 1000 or v-s.cur < 1e4 else 3 if jump < 5 else 5     # big jumps are often a misread extra digit
            if s.n < need: return None
            g = v-s.cur; s.cur = v; s.up += 1; s.last = t; s.low = []; return g
        if sub(v, s.cur) and v*3 > s.cur/10 and s.n < 8: return None
        s.low = [q for q in s.low if q <= v]+[v]                                       # lower and climbing by itself: new game, or another player on a shared display
        if len(s.low) >= 8: s.cur = v; s.down += 1; s.base = v; s.low = []; return 0
        return None
    def score(s): return s.up >= 3 and s.up >= 3*s.down and s.up >= 4*s.dips and s.cur >= 100
class Board:
    def __init__(s): s.P, s.ball, s.bc, s.bn, s.active, s.log, s.bonus, s.saved = [], None, None, 0, None, [], -1e9, -1e9
    def feed(s, t, X):
        for b, x, c in X:
            u = x.upper(); y = b[:, 1].mean(); r = b[1:3, 0].mean(); h = np.hypot(*(b[3]-b[0])); m = re.search(r"\bBALL\s*[#:]?\s*([1-9])\b(?!\s*[-X%])", u)
            if m and c > .7:
                v = int(m[1]); s.bn = s.bn+1 if v == s.bc else 1; s.bc = v
                if s.bn >= 2 and v != s.ball and v <= 5: s.ball = v; s.log.append((t, "ball", v))
            if re.search(r"\bBONUS\b", u) and "X" not in u.replace("BONUS", "") and t-s.bonus > 15 and h > 25: s.bonus = t; s.log.append((t, "bonus", u))
            if re.search(r"BALL\s*SAVED?\s*USED|BALL\s*SAVED", u) and t-s.saved > 6: s.saved = t; s.log.append((t, "saved", u))
            d = re.sub(r"\D", "", x)
            if c < .6 or len(d) < 2 or len(d) > 11 or len(re.sub(r"[\d,.\s:']", "", x)) > 0 or re.search(r"\.\d{1,2}$", x): continue
            p = next((p for p in s.P if abs(p.y-y) < .6*p.h and abs(p.r-r) < 1.3*p.h), None)
            if p is None: s.P.append(Place(r, y, max(h, 8))); p = s.P[-1]
            p.r += .1*(r-p.r); p.y += .1*(y-p.y); was = p.score(); g = p.read(int(d), t)
            if p.score() and g is not None:
                if s.active is not p and (s.active is None or g > 0): s.active = p; s.log.append((t, "up", (int(p.r), int(p.y))))
                s.log.append((t, "score", p.cur))
if __name__ == "__main__":
    for n in sys.argv[1:]:
        R = pickle.load(open(f"out/ocr2/{n}.pkl", "rb")); B = Board(); [B.feed(t, X) for t, X in R]
        print("==", n, f"{R[-1][0]:.0f}s"); print("  scores:", [(int(p.r), int(p.y), f"h{p.h:.0f}", p.cur, f"+{p.up}/-{p.down}") for p in B.P if p.score()])
        print("  events:", " ".join(f"{t:.0f}s {k}={v}" for t, k, v in B.log if k != "score")[:600])
