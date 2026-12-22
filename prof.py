import time,flippers,arms,sys
t=time.time()
for _ in flippers.frames(f"data/{sys.argv[1]}.mkv",60,dur=40):pass
a=time.time();print("decode 60fps",a-t)
ev,k=flippers.events(f"data/{sys.argv[1]}.mkv",dur=40);b=time.time();print("events",b-a,[len(e) for e in ev])
C=[flippers.cluster(e) for e in ev];c=time.time();print("cluster",c-b,[len(q) for q in C])
F=[arms.find(q)[0] for q in C];print("arms",time.time()-c)
