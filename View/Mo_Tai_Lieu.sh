#!/usr/bin/env bash

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
target="$script_dir/html/index.html"

if command -v open >/dev/null 2>&1; then
    open "$target"
elif command -v xdg-open >/dev/null 2>&1; then
    xdg-open "$target"
else
    echo "Mo file tai: $target"
fi
