# Neuralings Lab 8.8 | Independent validation and trial replay

This source patch requires Phase 8.7. It contains no runtime data. Keep the existing Training folder and use the same compiler, dependencies and Release configuration. The standard trainer, selection rules, mutation and fitness settings remain in place. Both features run inside the existing server on port 5051. Use a trusted private LAN.

## Laptop

Close the viewer. In the project root, check git status and protect local edits. Extract the ZIP into the folder that contains CMakeLists.txt, merging the folders and replacing matching files. Leave the family PC server running for both builds. Use Command Prompt.

    powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1

After the build and tests pass, review and publish the changes.

    git status --short
    git add CMakeLists.txt Networking/independent.hpp Networking/network_protocol.hpp Networking/replay.hpp PHASE88.md Server/holdout.hpp Server/main.cpp Server/replay_service.hpp Server/server.cpp Server/server.hpp Tests/independent_test.cpp Trainer/trial.hpp Viewer/client.cpp Viewer/client.hpp Viewer/main.cpp Viewer/replay_ui.hpp Viewer/validation_ui.hpp
    git diff --cached --stat
    git commit -m "Add independent validation and remote trial replay"
    git push

## Family PC

In the cloned source folder run

    git pull --ff-only
    git submodule update --init --recursive
    powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -ServerOnly

After the tests pass, note the existing validation group and world. Press Ctrl+C in the old server console and wait for Final save complete and process exit. Back up the entire Training directory and previous server executable. For the default deployment, use a new backup folder outside the runtime.

    powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $b=New-Item -ItemType Directory -Path ('C:\NeuralingsBackup-'+(Get-Date -Format yyyyMMdd-HHmmss)); Copy-Item 'C:\NeuralingsLabRuntime\Training' -Destination $b.FullName -Recurse; Copy-Item 'C:\NeuralingsLabRuntime\NeuralingsServer.exe' -Destination $b.FullName; Write-Host $b.FullName"

Check that the backup contains Training, its save, Validation and the previous executable. Close open CSVs. Run the normal upgrade from the source folder.

    powershell -NoProfile -ExecutionPolicy Bypass -File .\DeployLab.ps1
    C:\NeuralingsLabRuntime\StartLab.cmd

Do not use -Fresh, --new, --recheck-240 or a separate trainer. Verify that the server resumes the expected world and reports the previous validation group. CMake treats the exact recording hook revision as equivalent to the original 8.7 trial header. Changes in other simulation files, compiler or dependencies can change the group. If the group unexpectedly changes, stop and compare build settings before continuing. Keep archives in their original groups.

## Laptop viewer

Replace FAMILY_PC_IP with the usual address.

    build\Release\NeuralingsViewer.exe FAMILY_PC_IP

Open Trial replay in Server or Independent validation. Try standard world 430, brain 1797, seed 731013, with Independent unchecked. Press Load, then Last 5s, Follow 4x and Play replay. Slow playback or step frame by frame. Presets fill the fields for #1224 and #1797 on two seeds. Press Load after changing a preset. The clip title shows what is actually loaded.

The yellow triangle is the Neuraling. The blue trail covers three seconds. Seven rays show the last decision from the previous pose. Orange indicates a return inside half the sight range. The map draws one world tile, so rays and trails crossing its seam may be clipped. Playback controls affect only the recording. The main Server pause control still pauses live training.

The server reconstructs a completed trial using its saved weights and seed, then compares the outcome, tick and good and early meal counts to trials.csv. Those checks cannot prove every historical frame was identical. Missing or mismatched trials are refused. Check the server log if loading fails. Keep both candidates.v1 and results/trials.csv for standard replay. Only recorded combinations are available. One background recorder handles requests with one waiting slot. Transfers share the live connection and can briefly slow the viewer.

## Independent checks

World 430 is checked if archived in the current group. From the first 8.8 launch world onwards, each multiple of 50 is checked after standard rankings are committed. A separate worker takes the top ten by standard rank, or all candidates if fewer exist. Each receives the same 100 seeds for that checkpoint, starting at 100000000 + 100 times the world number. Trials run for up to 600 simulated seconds each. New checkpoints use disjoint seeds. Standard selection never reads the independent results.

A production pass requires survival in at least 80 trials, a good meal in at least 90 trials and at least 90% good meals overall. Standard passes are shown separately. The independent worker tests top candidates even when none have passed the standard check. Production counts unique combinations of weights and physical settings that have passed at least once. This is a screening criterion, not a guarantee of future survival.

Look under Training/Validation/<group>/Independent88 for history.csv and production.csv. The latter indexes the first passing archive for each unique brain. Each world-N folder contains the candidate copy, trials.csv, rankings.csv, validated_brains.v1 and summary.txt. Select a row in the viewer, choose a seed in the displayed range, and press Load to replay an independent trial.

Completed checks are restored on restart. Interrupted checks restart from the beginning. If an error is reported, inspect the console, close any open CSV files, correct storage problems and restart normally. Keep start.txt and completed folders intact. Back up the whole Training directory together.
