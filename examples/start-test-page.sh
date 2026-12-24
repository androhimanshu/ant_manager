#!/usr/bin/env bash
# Shows the test page to the connected phones, as http://localhost:8123.
# It is not reachable from the network. Ctrl+C stops it.
set -e
cd "$(dirname "$0")/page"
port=8123
phones=$(adb devices | awk 'NR > 1 && $2 == "device" { print $1 }')
[ -n "$phones" ] || { echo "No phone is connected."; exit 1; }
for phone in $phones; do
  adb -s "$phone" reverse "tcp:$port" "tcp:$port" > /dev/null
  echo "Ready on $phone: http://localhost:$port"
done
trap 'for phone in $phones; do adb -s "$phone" reverse --remove "tcp:$port" 2> /dev/null || true; done' EXIT
echo "Leave this running. Start it again after connecting another phone. Ctrl+C stops it."
python3 -m http.server "$port" --bind 127.0.0.1
