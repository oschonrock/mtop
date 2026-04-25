#!/usr/bin/env bash

awk '
/^[0-9a-f]/ {
    path = $NF

    if (path ~ /^\//) {
        lib = path
    } else if (path ~ /^\[.*\]$/) {
        lib = path   # keep [heap], [stack], etc.
    } else {
        lib = "[anon:unlabeled]"
    }
}
/^Pss:/ {
    pss[lib] += $2
}
END {
    for (l in pss)
        printf "%10d kB  %s\n", pss[l], l
}' /proc/$1/smaps | sort -nr
