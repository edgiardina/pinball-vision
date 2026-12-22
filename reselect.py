import pickle,glob,discover,copy,warnings;warnings.simplefilter("ignore")
for p in glob.glob("out/*.final.pkl"):
    if "new_" in p: continue
    Z=pickle.load(open(p,"rb"));Z["B"]=discover.select(copy.deepcopy(Z["S"]));pickle.dump(Z,open(p,"wb"))
