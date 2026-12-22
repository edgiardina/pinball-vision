import pickle,numpy as np,cmp,drains2,gate
from ball import passage,chain
BAD={("b_electricbat",87.9),("b_papa_ppo19c",41.2),("ironman_35",9.9),("ironman_35",14.0),("ironman_35",50.4),("new_nepl2",94.3)};UNC={("b_beast",70.7),("silverball_60",5.1),("new_xbattle",63.7)}
import glob,os
rows=[]
for p in sorted(glob.glob("out/d4/*.pkl")):
    n=os.path.basename(p)[:-4];Z=pickle.load(open(p,"rb"));L=Z["L"];tipy=max(Z["pair"][0][1][1],Z["pair"][1][1][1])
    for e in drains2.drains(Z):
        t=e["t"];s=round(float(e["f"])/60,1)
        if gate.visible(n,e["f"]/60,Z["pair"])<.6: continue
        k=(n,s);lab="BAD" if any(n==a and abs(s-b)<.3 for a,b in BAD) else "unc" if any(n==a and abs(s-b)<.3 for a,b in UNC) else "ok"
        w=t[t[:,0]>t[-1,0]-40];xy=w[:,1:3];step=np.hypot(*np.diff(xy,axis=0).T)/np.maximum(1,np.diff(w[:,0]))/L
        fit=0.
        if len(w)>5:
            u=(w[:,0]-w[0,0])/40.;fit=max(np.sqrt(np.mean((np.polyval(np.polyfit(u,xy[:,i],3),u)-xy[:,i])**2)) for i in(0,1))/L
        after=[q for q in Z["D"] if e["f"]+6<q[0]<e["f"]+120 and q[2]<tipy-.3*L]
        nxt=min([x[0,0] for x in Z["T"] if x[0,0]>e["f"]+6 and x[:,2].min()<tipy-.3*L] or [1e9])-e["f"]
        rows.append((lab,n,s,e["side"],len(t),round(float(t[:,3].mean()),2),round(float(t[:,3].max()),2),round(len(w)/(w[-1,0]-w[0,0]+1),2),round(float(fit),3),round(float(step.max()),2),round((e["t"][-1,2]-tipy)/L,2),round(min(nxt,9999)/60,1),len(after)))
print("label clip t side len meanS maxS fill fit maxstep below next after")
for r in rows:
    if r[0]!="ok":print(*r)
O=[r for r in rows if r[0]=="ok"];print(len(O),"ok. percentiles 0/5/25/50/75/95/100")
for i,nm in zip(range(4,13),"len meanS maxS fill fit maxstep below next after".split()):print(nm,np.percentile([r[i] for r in O],[0,5,25,50,75,95,100]).round(2))
pickle.dump(rows,open("out/feat.pk","wb"))
