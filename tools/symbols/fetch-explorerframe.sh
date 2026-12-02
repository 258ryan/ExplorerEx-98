#!/bin/sh
# Downloads ExplorerFrame.dll and its public symbols for one Windows build from
# Microsoft's symbol server, then lists the public symbols as section/offset/name.
# usage: fetch-explorerframe.sh <TimeDateStamp decimal> <SizeOfImage decimal> <outdir>
# The stamp and size for each update are listed on winbindex.m417z.com.
# Windows 10 22H2 19045.6282 (10.0.19041.6280): 1674510236 2457600
set -e
stamp=$1 size=$2 out=$3
mkdir -p "$out"
id=$(printf '%08X%x' "$stamp" "$size")
curl -sfL -o "$out/ExplorerFrame.dll" "https://msdl.microsoft.com/download/symbols/explorerframe.dll/$id/explorerframe.dll"
guid=$(llvm-readobj --coff-debug-directory "$out/ExplorerFrame.dll" | sed -n 's/.*PDBGUID: (\(.*\))/\1/p' | tr -d ' ')
age=$(llvm-readobj --coff-debug-directory "$out/ExplorerFrame.dll" | sed -n 's/.*PDBAge: \([0-9]*\)/\1/p')
g=$(echo "$guid" | sed -E 's/^(..)(..)(..)(..)(..)(..)(..)(..)(.*)$/\4\3\2\1\6\5\8\7\9/')
curl -sfL -o "$out/ExplorerFrame.pdb" "https://msdl.microsoft.com/download/symbols/explorerframe.pdb/$g$(printf '%X' "$age")/explorerframe.pdb"
llvm-pdbutil dump --publics "$out/ExplorerFrame.pdb" | python3 -I -c '
import re,sys
t=sys.stdin.read()
for m in re.finditer(r"S_PUB32 \[size = \d+\] `([^`]*)`\s*\n\s*flags = [^,]*, addr = (\d+):(\d+)",t):
    print(f"{int(m.group(2))}\t{int(m.group(3)):x}\t{m.group(1)}")' > "$out/syms.tsv"
echo "$out/syms.tsv: $(wc -l < "$out/syms.tsv") symbols"
