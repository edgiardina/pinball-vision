import re,pickle,glob,os,numpy as np,gate,drains2,ball
from gate import FALSE,UNCLEAR
gate.R={**pickle.load(open("out/r3/find.pkl","rb")),**pickle.load(open("out/blind3/find_all.pk","rb"))}
FIX={("new_xbattle",14.5):"center",("new_xclash",52.2):"right outlane",("tron_60",50.3):"left outlane",("b_ie_indisc20c",52.3):"center"}
BF={("b_beast",70.7),("b_df_deadpool",90.7),("b_fox_papa22c_b",5.9),("b_fox_papa22c_b",27.8),("b_fox_papa22c_b",78.7),("b_ie_indisc19c",10.1),("b_ie_indisc19c",29.4)}
def truth():
    T={}
    for f in("out/d3/log","out/blind3/d/log"):
        for l in open(f):
            m=re.match(r"(\S+) tracks",l)
            if m:
                for t,s in re.findall(r"\((?:np\.float64\()?([\d.]+)\)?, '([^']+)'",l):
                    k=(m[1],float(t))
                    if k not in FALSE|UNCLEAR|BF:T.setdefault(m[1],[]).append((float(t),FIX.get(k,s)))
    return T
def run(fn):
    T=truth();tot=ok=ty=0;lost=[];new=[];wrong=[]
    for p in sorted(glob.glob("out/d4/*.pkl")):
        n=os.path.basename(p)[:-4];Z=pickle.load(open(p,"rb"));E=[(round(float(e["f"])/60,1),e["side"]) for e in fn(Z) if gate.visible(n,e["f"]/60,Z["pair"])>=.6];u=set()
        for t,s in T.get(n,[]):
            tot+=1;h=[i for i,e in enumerate(E) if abs(e[0]-t)<1.6]
            if h:ok+=1;u|=set(h);ty+=E[h[-1]][1]==s;E[h[-1]][1]!=s and wrong.append((n,t,s,E[h[-1]][1]))
            else:lost.append((n,t,s))
        new+=[(n,*e) for i,e in enumerate(E) if i not in u]
    return tot,ok,ty,lost,wrong,new
if __name__=="__main__":
    for nm,fn in(("old rule",ball.drains),("new rule",drains2.drains)):
        tot,ok,ty,lost,wrong,new=run(fn);print(f"{nm}: found {ok}/{tot}, type right {ty}, new {len(new)}\n lost {lost}\n wrong {wrong}")
    print("new:",new);pickle.dump(new,open("out/d4new.pk","wb"))
