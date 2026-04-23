#!/usr/bin/env bash

# (Invoke-RestMethod -Uri 'https://www.bing.com/HPImageArchive.aspx?format=rss&idx=0&n=1&mkt=it-IT' | Select-Object -ExpandProperty link) -replace '1920x1080','UHD' | ForEach-Object { Write-Output https://www.bing.com$_ }

IDX=$1
[[ -z $IDX ]] && IDX=0

MKT=it-IT # en-US

urlpath=$( \
curl -H 'Cookie: MUID=218EBE7BCF496D300365AB0BCE906C3A' -A 'Mozilla/5.0 (X11; Linux x86_64; rv:134.0) Gecko/20100101 Firefox/134.0' "https://www.bing.com/HPImageArchive.aspx?format=rss&idx=${IDX}&n=1&mkt=${MKT}" \
| nix-shell -p libxml2 --command 'xmllint --xpath "/rss/channel/item/link/text()" -' \
| sed 's/1366x768/1920x1080/g' \
| sed 's/1920x1080/UHD/g' \
#| sed 's/1366x768/3840x2160/g' \
)
echo "https://www.bing.com$urlpath"
curl "https://www.bing.com$urlpath" \
| tee ~/.bg/$(date +%s) | feh --bg-scale --no-fehbg -
