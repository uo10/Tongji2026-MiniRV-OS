#!/usr/bin/env bash

set -eu

caller_directory=$PWD
bridge_directory=$(dirname "$(realpath "$0")")
export MINIRV_WSL_START_PROCESS_BRIDGE
MINIRV_WSL_START_PROCESS_BRIDGE=$(wslpath -w \
    "$bridge_directory/start-process-bridge.ps1")
export WSLENV="${WSLENV:+$WSLENV:}MINIRV_WSL_START_PROCESS_BRIDGE"
expect_file_path=0
translated_arguments=()

for argument in "$@"; do
    if [ "$expect_file_path" -eq 1 ]; then
        translated_arguments+=("$(wslpath -w "$(realpath "$caller_directory/$argument")")")
        expect_file_path=0
    elif [ "$argument" = "-File" ]; then
        translated_arguments+=("$argument")
        expect_file_path=1
    elif [[ "$argument" = *.elf ]]; then
        translated_arguments+=("$(realpath "$caller_directory/$argument")")
    else
        translated_arguments+=("$argument")
    fi
done

# cmd.exe cannot use a WSL UNC directory as its current directory.  The test
# tools receive absolute Linux paths above, so use a stable Windows directory
# while Windows PowerShell launches the small wsl.exe tool bridges.
cd /mnt/c/Windows
exec powershell.exe "${translated_arguments[@]}"
