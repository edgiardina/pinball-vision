"""Count a drain only if both main flippers were visible in the frames around it."""
import re,pickle,numpy as np
import ball
R=pickle.load(open("out/r3/find.pkl","rb")); FPS=4
FALSE={("new_nepl2",36.4),("new_pint17_2",130.0),("new_pint17_2",132.3),("new_xback_a",101.4),("new_xbattle",99.4),("new_xbattle",133.6),("nyc_satin_60",4.7)}
UNCLEAR={("clash_finals_35",74.4),("summer_open_35",37.8),("transformers",129.4),("winter_main_35",15.7)}
def visible(n,t,pair):
    A=R[n][1]; w=A[(A[:,5]/FPS>t-1.0)&(A[:,5]/FPS<t+.5)]; fr=max(1,len(np.arange(np.ceil((t-1)*FPS),np.floor((t+.5)*FPS)+1))); o=[]
    for p,_,L in pair:
        h=w[np.hypot(w[:,1]-p[0]/2,w[:,2]-p[1]/2)<12]; base=A[np.hypot(A[:,1]-p[0]/2,A[:,2]-p[1]/2)<12]; o.append(len(set(h[h[:,0]>.4*np.median(base[:,0]),5]))/fr)
    return min(o)
if __name__=="__main__":
    out={}
    for l in open("out/d3/log"):
        m=re.match(r"(\S+) tracks",l)
        if not m: continue
        Z=pickle.load(open(f"out/d3/{m[1]}.pkl","rb"))
        for t,s in re.findall(r"\((?:np\.float64\()?([\d.]+)\)?, '([^']+)'",l):
            k=(m[1],float(t)); v=visible(*k,Z["pair"]); c="false" if k in FALSE else "unclear" if k in UNCLEAR else "real"; out.setdefault(c,[]).append((round(v,2),*k,s))
    for c,q in out.items(): print(c,len(q),"kept",sum(x[0]>=.6 for x in q)); print("   dropped" if c=="real" else "   all",[x for x in sorted(q) if x[0]<.6 or c!="real"])
