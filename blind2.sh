export OPENBLAS_NUM_THREADS=1
L=$(ls data_new | sed 's/.mkv//')
echo "$L" | xargs -P 7 -I{} timeout 900 python -W ignore discover.py {} > out/blind2.log 2>&1
echo "$L" | xargs -P 6 -I{} timeout 300 python -W ignore ball.py {} > out/blind2_drains.log 2>&1
sha1sum -c out/frozen2/SHA1
