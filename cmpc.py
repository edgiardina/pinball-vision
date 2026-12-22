"""Compare the C++ engine's drains with the ones checked by eye."""
import re,glob,os,sys,collections,cmp,pickle
O=sys.argv[1];T=cmp.truth();S=pickle.load(open("out/d4new.pk","rb"));BAD={("b_electricbat",87.9),("b_papa_ppo19c",41.2),("ironman_35",9.9),("ironman_35",14.0),("ironman_35",50.4),("new_nepl2",94.3)};UNC={("b_beast",70.7),("silverball_60",5.1),("new_xbattle",63.7)}
for n,t,s in S:
    if (n,t) not in BAD|UNC and not any(abs(t-a)<1.6 for a,_ in T.get(n,[])):T.setdefault(n,[]).append((t,s))
R=collections.Counter();lost=[];new=[];wrong=[];nof=[]
for p in sorted(glob.glob(O+"/*.txt")):
    n=os.path.basename(p)[:-4];x=open(p).read()
    if "\nframes" not in x:continue
    g="pub" if n.startswith("b_") else "own";R[g,"clips"]+=1;m=re.search(r'"flippers":(\d+)',x);dur=int(re.search(r"\nframes (\d+)",x)[1])/60
    if "ready" not in x.split("arm")[0]:nof.append(n)
    E=[(float(a),b) for a,b in re.findall(r"drain ([\d.]+) (.+)",x)];u=set()
    for t,s in T.get(n,[]):
        if t+4>dur:R[g,"cut off"]+=1;continue
        R[g,"known"]+=1;h=[i for i,e in enumerate(E) if abs(e[0]-t)<1.6]
        if h:R[g,"found"]+=1;u|=set(h);k=E[h[-1]][1]==s;R[g,"type ok"]+=k;k or wrong.append((n,t,s,E[h[-1]][1]))
        else:lost.append((n,t,s))
    new+=[(n,*e,"KNOWN FALSE" if any(n==a and abs(b-e[0])<1 for a,b in BAD|cmp.BF|cmp.FALSE) else "unclear" if any(n==a and abs(b-e[0])<1 for a,b in UNC|cmp.UNCLEAR) else "?") for i,e in enumerate(E) if i not in u]
print(dict(R));print("lost",lost);print("wrong",wrong);print("new",new);print("no flippers",nof);pickle.dump([q[:3] for q in new],open("out/cnew.pk","wb"))
