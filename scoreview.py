"""List every place on screen where a number keeps showing up, with its readings over time."""
import pickle,sys,re,numpy as np
def places(R):
    G=[]
    for t,X in R:
        for b,s,c in X:
            d=re.sub(r"\D","",s)
            if len(d)<2 or len(re.sub(r"[\d,.\s:']","",s))>2: continue
            r=b[1:3,0].mean();y=b[:,1].mean();h=b[3,1]-b[0,1]          # scores grow to the left, so follow the right edge
            for g in G:
                if abs(g["y"]-y)<.6*g["h"] and abs(g["r"]-r)<1.2*g["h"]: g["v"].append((t,s,round(c,2)));g["y"]+=.1*(y-g["y"]);g["r"]+=.1*(r-g["r"]);break
            else: G.append(dict(r=r,y=y,h=max(h,8),v=[(t,s,round(c,2))]))
    return G
if __name__=="__main__":
    for n in sys.argv[1:]:
        R=pickle.load(open(f"out/ocr2/{n}.pkl","rb"));print("==",n,len(R))
        for g in sorted(places(R),key=lambda g:-len(g["v"])):
            if len(g["v"])<.08*len(R): continue
            o=[];
            for t,s,c in g["v"]:
                if not o or o[-1][1]!=s:o.append([t,s,1])
                else:o[-1][2]+=1
            print("(%d,%d h%d) n%d distinct%d"%(g["r"],g["y"],g["h"],len(g["v"]),len({s for _,s,_ in g["v"]}))," ".join(f"{t:.0f}:{s}x{k}" for t,s,k in o[:26]))
