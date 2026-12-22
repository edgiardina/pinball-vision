import pickle,sys,numpy as np,find,truth
R=pickle.load(open(f"out/{sys.argv[1]}/find.pkl","rb"));T=[0]*3;U=0
for n,(k,A,_) in R.items():
    f=find.flippers(A,0);t=truth.look(n);mid=lambda x:x["p"]+x["L"]*.5*np.mean([[np.cos(b),np.sin(b)] for b in x["a"]],0)
    if t:
        h=[any(np.hypot(*(mid(x)-q))<20 for x in f) for q in t];T[sum(h)]+=1;o=[x for x in f if all(np.hypot(*(mid(x)-q))>=20 for q in t)]
    else: h=None;o=f
    if h is None and o or h and (sum(h)<2 or o): print(n,"idle/unscored" if h is None else f"main {sum(h)}/2","others",[(*x["p"].astype(int).tolist(),x["n"],round(float(x["score"]),2),x["moves"]) for x in o])
print("both",T[2],"one",T[1],"none",T[0])
