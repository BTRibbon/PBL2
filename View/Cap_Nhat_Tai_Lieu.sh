#!/usr/bin/env bash

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir" || exit 1

if ! command -v doxygen >/dev/null 2>&1; then
    echo "[-] Khong tim thay doxygen! Cai dat bang: brew install doxygen graphviz"
    [[ -t 0 ]] && read -r -p "Nhan Enter de thoat..."
    exit 1
fi

echo "Dang cap nhat so do va tai lieu Doxygen..."
doxygen Doxyfile
echo "Hoan tat!"
[[ -t 0 ]] && read -r -p "Nhan Enter de thoat..."
