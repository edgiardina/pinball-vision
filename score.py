import pickle,glob,sys,os,numpy as np,truth
T=[0,0,0];ex=0;idle=0;rows=[];by={}
for p in sorted(glob.glob("out/*.final.pkl")):
    n=os.path.basename(p)[:-10];L=truth.look(n)
    if L is None or (len(sys.argv)>1 and os.path.getmtime(p)<os.path.getmtime(sys.argv[1])): continue
    Z=pickle.load(open(p,"rb"));A=[a for g in Z["B"] for a in g]
    mid=lambda a:np.mean([[a["px"]+a["L"]*.5*np.cos(a[k]),a["py"]+a["L"]*.5*np.sin(a[k])] for k in "ab"],0)
    hit=[any(np.hypot(*(mid(a)-q))<24 for a in A) for q in L];used=sum(any(np.hypot(*(mid(a)-q))<24 for q in L) for a in A)
    if not L: idle+=len(A)>0;rows.append(f"{n}: idle, reported {len(A)}");continue
    T[sum(hit)]+=1;v=n.rsplit("_",1)[0] if n[-3]=="_" else n;by[v]=max(by.get(v,0),sum(hit));ex+=len(A)-used
    if sum(hit)<2 or len(A)>used: rows.append(f"{n}: main {sum(hit)}/2, others {[(int(a['px']),int(a['py']),round(a['q'],2),round(a['hold'],2) if 'hold' in a else 0) for a in A if not any(np.hypot(*(mid(a)-q))<24 for q in L)]} {Z.get('sec',0):.0f}s")
print("\n".join(rows));print("clips: both",T[2],"one",T[1],"none",T[0],"| other arms",ex,"| idle clips with reports",idle,"| videos with both:",sum(v==2 for v in by.values()),"of",len(by))
