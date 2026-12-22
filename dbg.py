import pickle,sys,numpy as np,find,truth
R=pickle.load(open("out/r2/find.pkl","rb"))
for n in ["winter_classics_35","winter_classics_60","nyc_wizard_35","paragon_60","pinburgh_35","nyc_monaco_35","nyc_argosy_60","dnd_35","clash_finals_60","transformers"]:
    A=R[n][1];print("==",n,len(A)); used=np.zeros(len(A),bool); k=0
    for j in np.argsort(-A[:,0]):
        if used[j]: continue
        m=~used&(np.hypot(A[:,1]-A[j,1],A[:,2]-A[j,2])<9);used|=m;q=A[m]
        if len(q)<25: continue
        v=q[:,3:5]-q[:,1:3];a=np.degrees(np.arctan2(v[:,1],v[:,0]));
        if abs(np.median(a))>90:a=a%360
        print("  (%d,%d) n%d s%.2f L%.0f angles"%(*np.median(q[:,1:3],0),len(q),q[:,0].mean(),np.median(np.hypot(*v.T))),np.percentile(a,[0,2,10,50,90,98,100]).round().astype(int));k+=1
        if k>7:break
