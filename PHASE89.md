# Neuralings Lab 8.9 | Collision diagnostics

This source patch requires Phase 8.8. It contains no runtime data. Keep the existing Training folder and use the same compiler, dependencies and Release configuration. The standard trainer, selection rules, mutation and fitness settings remain in place. Diagnostics run inside the existing server on port 5051. Use a trusted private LAN.

## Laptop

Close the viewer. In the project root, check git status and protect local edits. Extract the ZIP into the folder that contains CMakeLists.txt, merging the folders and replacing matching files. Leave the family PC server running for both builds. Use Command Prompt.

    powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1

After the build and tests pass, review and publish the changes.

    git status --short
    git add CMakeLists.txt Networking/collision.hpp Networking/network_protocol.hpp PHASE89.md Server/diagnostics.hpp Server/main.cpp Server/server.hpp Tests/collision_test.cpp Viewer/client.cpp Viewer/client.hpp Viewer/collision_ui.hpp Viewer/main.cpp Viewer/replay_ui.hpp
    git diff --cached --stat
    git commit -m "Add collision diagnostics and World 660 replay presets"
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

Do not use -Fresh, --new, --recheck-240 or a separate trainer. Verify that the server resumes the expected world and reports the previous validation group. This patch leaves the Phase 8.8 simulation and validation fingerprint inputs untouched. Changes in other simulation files, compiler or dependencies can change the group. If the group unexpectedly changes, stop and compare build settings before continuing. Keep archives in their original groups.

## Laptop viewer

Replace FAMILY_PC_IP with the usual address.

    build\Release\NeuralingsViewer.exe FAMILY_PC_IP

## Verify the first run

Open Collision diagnostics in the Server window. The family PC reads the current validation group's saved brain archives and trial logs automatically. Standard World 660 is first if available. Expect 917 collisions in that report. The worker also checks independent World 650 and subsequent completed checkpoints of both kinds. Additional CPU use can slow training while catching up. This is a single extra background worker in the existing server.

The dashboard keeps World 660 alongside the latest standard and independent results. An empty report while waiting for files is different from a completed report with zero collisions. If progress never starts, check the server console for the validation group and confirm env-660/candidates.v1 and env-660/results/trials.csv exist together. A CSV alone cannot reconstruct movements. No separate trainer command is required.

For the first replay, open Trial replay, choose 731003 on the World 660 / #3103 line and press Load. Use Last 5s and Follow 4x. First matching ray jumps to the frame showing that sensor reading if there was one. Use the single frame controls to inspect the preceding pose and subsequent reaction. Repeat with 731005 and 731020. Expected contacts occur at about 60.28, 194.55 and 92.65 seconds. To compare a difficult layout, use standard world 660 seed 731002 and compare #1797 (collision at 188.35 seconds) with #3103 (survived).

## What the numbers mean

The denominator is collisions within that checkpoint. Successful trials and starvation are excluded. The CSV contains one row per collision.

- Speed is in world units per second. The CSV includes the speed before the final decision and the movement speed at impact. Vertex 0 is the nose, 1 and 2 are the rear corners. If multiple corners touch, the first in that order is reported.
- Warning is the earliest of seven active sensor returns reaching that same grid cell within the final two seconds. Detection distance is along the ray, rounded to the simulation's unit sampling steps. The closest matching ray wins a tie. Warning time is measured from sensing before movement to collision after movement. It may include a gap in visibility. Adjacent cells on one continuous wall count separately. No match leaves the three warning fields empty.
- Late means a detected warning of at most 15 frames (0.25 seconds). No match and late are separate categories. Mean warning and distance use detected cases only.
- The final 30 decisions (0.5 seconds or less) are checked for absolute turn output or negative acceleration output reaching 0.25. Commands can predate detection. Steering cost sums the actual steering deduction formula over that window. It cannot establish that the penalty caused a crash.
- Food signal means a nonzero food input reached the brain. Hunger gates this input. Both sides close means both side rays simultaneously returned within 1.5 grid cells. These are indicators for further review, not proof of pursuit or entrapment. Categories can overlap.

## Files on the family computer

    C:\NeuralingsLabRuntime\Training\Validation\<group>\Diagnostics89\standard-660\collisions.csv
    C:\NeuralingsLabRuntime\Training\Validation\<group>\Diagnostics89\independent-650\collisions.csv

Each completed report has a summary.txt alongside the CSV. Completed reports are reused. Interrupted reports restart on the next launch. A mismatch in outcome, tick or meal counts stops publication of that checkpoint. Consult the server console, resolve any archive or build mismatch and restart to retry. Matching those fields is a consistency check, not proof of exact historical frame identity.

For the next review, share standard-660/collisions.csv and the latest independent collisions.csv with their world numbers. Keep Training out of Git.
