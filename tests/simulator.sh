#!/bin/sh
set -eu
store=$(mktemp -d "$2/simulator.XXXXXX")
trap 'rm -rf "$store"' EXIT
ext=ppm
expected=1
if [ "${3:-}" = "--vision-demo" ]; then expected=2; fi
if [ "${3:-}" = "--jpeg" ]; then ext=jpg; fi
program=$1
shift 2
"$program" --data "$store" --exercise "$@"
set -- "$store"/photos/*."$ext"
test "$#" -eq "$expected" && test -s "$1"
set -- "$store"/spool/*.pbm
test "$#" -eq 1 && test -s "$1"
test "$(sed -n '1p;2q' "$1")" = P4
test "$(sed -n '2p;3q' "$1")" = '384 256'
