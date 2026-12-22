import numpy as np
def good(t, L):
    """A ball's path is locally smooth: little jitter around a short quadratic fit."""
    if len(t) < 12: return None
    f, xy = t[:, 0], t[:, 1:3]; e = np.zeros(len(t))
    for i in range(len(t)):
        a, b = max(0, i-4), min(len(t), i+5); u = f[a:b]-f[i]; e[i] = np.hypot(*(np.array([np.polyval(np.polyfit(u, xy[a:b, k], 2), 0) for k in (0, 1)])-xy[i]))
    return e < .05*L
