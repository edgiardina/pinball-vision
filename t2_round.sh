#!/bin/bash
# bash t2_round.sh NAME EXTRA.pkl STEPS : train, then rerun the test clips with the new net and score it on the hand marks
set -e; PY=.venv/Scripts/python.exe; mkdir -p out/t2/net
HELD=t2_xmen_35,t2_xmen_65,t2_steelcity_64,t2_summerstrk_78,t2_choptop16_8,t2_steelcity_8
nice -n 10 $PY -W ignore ball_train.py all $3 out/t2/net/$1.pt $2 $HELD ${4:-out/balltrain.pkl}
nice -n 10 $PY -W ignore t2_track.py test out/t2/net/$1.pt $1
$PY t2_score.py old; $PY t2_score.py $1; echo ROUND-DONE
