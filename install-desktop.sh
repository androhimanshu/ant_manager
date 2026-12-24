#!/usr/bin/env bash
# Add Ant Manager to your application menu.
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p ~/.local/share/applications
cat > ~/.local/share/applications/ant-manager.desktop <<DESK
[Desktop Entry]
Type=Application
Name=Ant Manager
Comment=Toggle Android airplane mode over ADB
Exec=$DIR/run.sh
Icon=network-wireless
Terminal=false
Categories=Utility;Development;
DESK
echo "Installed: ~/.local/share/applications/ant-manager.desktop"
