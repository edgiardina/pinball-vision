import pickle,sys
for n in "nepl1_35 nyc_satin_60 pinburgh_60 pokemon_35 pokemon_60 silverball_35 silverball_60 summer_backhand_35 winter_classics_35 globetrotters_60 nascar_35 winter_main_35 tron_35 nyc_argosy_35 ironman_35 pinburgh_35".split():
    S=pickle.load(open(f"out/{n}.final.pkl","rb"))["S"];print(n,len(S),"candidates")
    for a in sorted(S,key=lambda a:-a["q"]*a["two"]*a["qual"])[:4]:
        f=[k for k,b in dict(short=a["L"]<14,two=a["two"]<.75,qual=a["qual"]<.85,q10=a["q10"]<.6,con=a["con"]<.5,score=a["q"]*a["two"]*a["qual"]<.55,few=len(a["press"])<3).items() if b]
        print("   (%.0f,%.0f) L%.0f fit %.2f two %.2f q %.2f p10 %.2f con %.2f n%d %s"%(a["px"],a["py"],a["L"],a["q"],a["two"],a["qual"],a["q10"],a["con"],a["n"],f or "ACCEPTED"))
