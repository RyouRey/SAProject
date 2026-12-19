fn(){ awk -v n="<$1" 'index($0,n)&&/>:$/&&!/@plt>:$/{p=1} p&&/^$/{exit} p' /home/claude/full.txt | sed -E 's/<_GLOBAL[^>]*>//; s/<C[A-Za-z]+::[^>]*\+(0x[0-9a-f]+)>/<+\1>/; s/^  //; s/:\s+\t?/ /'; }
