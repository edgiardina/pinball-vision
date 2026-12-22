export OPENBLAS_NUM_THREADS=1
printf '%s\n' "$@" | xargs -P 9 -I{} timeout 600 python -W ignore discover.py {} > out/run.log 2>&1; echo DONE >> out/run.log
