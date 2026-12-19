# dis ADDRHEX [n]  : disassembly from function starting at addr
dis(){ awk -v a="$(printf '%016x' 0x$1)" 'index($0,a" <")==1{p=1} p&&/^$/{exit} p' /home/claude/full.txt | head -${2:-40}; }
# callers NAME : count of bl to name (plt or direct)
callers(){ grep -F "<$1" /home/claude/full.txt | grep -E "\s(bl|b)\s" | wc -l; }
