n=$1; O=${2:-out/c1}; R=${3:-plugin/run1}; case $n in b_*) d=data_blind;; new_*) d=data_new;; *) d=data;; esac
$R/pinball_cli.exe plugin/data $d/$n.mkv > $O/$n.txt 2>&1 || echo FAIL $n
