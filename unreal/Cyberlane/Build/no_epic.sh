#!/usr/bin/env bash
# Runs on the build machine: usage data and unattended crash reports off for every project copy of this engine and
# this user. Run again at any time; it changes nothing that is already set.
set -u
E=${1:?usage: no_epic.sh <engine root, the folder that holds Engine/>}/Engine
B=$E/Config/BaseEditorSettings.ini
[ -f "$B.before-no-epic" ] || cp -p "$B" "$B.before-no-epic"
sed -i 's/^bSendUnattendedBugReports=True/bSendUnattendedBugReports=False/; s/^bSendUsageData=True/bSendUsageData=False/' "$B"
grep -n "bSendUnattendedBugReports\|bSendUsageData" "$B"
U=$HOME/.config/Epic/UnrealEngine/5.8/Saved/Config/LinuxEditor/EditorSettings.ini
if ! grep -q "bSendUsageData=False" "$U"; then
  printf '\n[/Script/UnrealEd.AnalyticsPrivacySettings]\nbSendUsageData=False\n\n[/Script/UnrealEd.CrashReportsPrivacySettings]\nbSendUnattendedBugReports=False\n' >> "$U"
fi
grep -n "bSendUnattendedBugReports\|bSendUsageData" "$U"
ls -la "$E/Binaries/Linux/CrashReportClient" "$E/Binaries/Linux/CrashReportClientEditor" | cut -c1-60
