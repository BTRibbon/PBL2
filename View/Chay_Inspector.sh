#!/usr/bin/env bash

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir" || exit 1

if [[ -t 1 ]]; then
    printf '\033]0;PBL2 - Inspector Theo Doi & Giai Ma Du Lieu\007'
fi

if pkill -x inspector >/dev/null 2>&1; then
    sleep 1
fi

if command -v g++ >/dev/null 2>&1; then
    cxx=g++
elif command -v clang++ >/dev/null 2>&1; then
    cxx=clang++
else
    echo "[-] Khong tim thay trinh bien dich C++ (g++ hoac clang++)!"
    [[ -t 0 ]] && read -r -p "Nhan Enter de thoat..."
    exit 1
fi

if ! "$cxx" -std=c++17 -O2 inspector.cpp -o inspector; then
    echo "[-] Loi khi bien dich inspector.cpp!"
    [[ -t 0 ]] && read -r -p "Nhan Enter de thoat..."
    exit 1
fi

./inspector "$@"
exit_code=$?

if [[ -t 0 && $exit_code -ne 130 ]]; then
    read -r -p "Nhan Enter de thoat..."
fi

exit "$exit_code"
