# Neuralings Lab 9.0 | Reverse movement

This source patch requires Phase 8.9. It contains no runtime data. Keep the existing Training folder and use the same compiler, dependencies and Release configuration. The server and viewer both need rebuilding. Port 5051 is unchanged. The old population seeds a separate experiment on first launch. Use a trusted private LAN.

## Laptop

Close the viewer. In the project root, check git status and protect local edits. Extract the ZIP into the folder that contains CMakeLists.txt, merging the folders and replacing matching files. Leave the family PC server running for both builds. Use Command Prompt.

    powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1

After the build and tests pass, review and publish the changes.

    git status --short
    git add CMakeLists.txt Core/neuraling.cpp Core/parameters.hpp Core/statistics.hpp Core/world.cpp DeployLab.ps1 Networking/collision.hpp PHASE90.md Server/diagnostics.hpp Server/main.cpp Server/reverse_run.hpp Server/validation.hpp Tests/reverse_test.cpp Tests/spawn_test.cpp Tests/statistics_test.cpp Trainer/compare.cpp Viewer/collision_ui.hpp Viewer/main.cpp Viewer/replay_ui.hpp Viewer/statistics.hpp
    git diff --cached --stat
    git commit -m "Enable evolved reverse movement and paired validation"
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

Keep the existing Training folder. Do not use -Fresh, -ImportTraining, --new or --recheck-240 for the upgrade. The server should print Phase 9.0, a data folder ending in Training\Reverse90, and the previous world number. A new validation group and initially empty graphs are expected.

## Laptop viewer

    cd /d C:\NeuralingsLab
    build\Release\NeuralingsViewer.exe 192.168.1.246

Use the family PC's current LAN address if it has changed. Orange indicates reverse movement. A selected Neuraling stays blue. Population Statistics shows the live reverse count and mean speed magnitude. Select a Neuraling to see signed velocity and its input. Collision diagnostics show the proportion of impacts while reversing. In Trial replay, choose Latest standard winner after a new validation finishes, choose the seed, then Load.

## Where the data goes

Phase 9.0 runs on the family PC. On the first normal launch the server copies Training/neuralings_save.json to Training/Reverse90. It keeps the current Neuralings, brain weights, world number and simulation time using the existing save format. The original save format does not checkpoint RNG state or visited-cell history, so restarts are not frame-exact.

If present, Training/neuralings_brains.v1 is copied unchanged as Reverse90/starting_brains.v1. The new active archive keeps the IDs, serial, weights and metadata, with a -60 minimum velocity in each candidate's body. The initial library is available for selection, and newly selected candidates can replace entries. Earlier rankings and passes are excluded. The standard validator runs every 10 completed worlds and independent checks every 50. Qualification still requires 80% survival, 90% of trials fed and 90% meal accuracy.

All new saves, statistics, production results, replays and diagnostics use the Reverse90 folder. Old checkpoints remain in Training/Validation. The new viewer queries the active experiment only. Allow a full 10-world window for the rolling selection pool to fill. Starting partway through a world means some initial lifetime scores include time under the old rules.

On restart, the server resumes Reverse90 directly. If a partial Reverse90.pending directory is reported after an interrupted first start, inspect and move that pending directory aside before retrying. Never replace an existing reverse save with the original to fix a startup error. Back up the entire Training tree, including Reverse90. To resume the forward run, stop the server cleanly, restore the old executable from your backup and use the old viewer. The forward run resumes from the original checkpoint. The two branches cannot share port 5051 simultaneously.

## Movement rules

The existing acceleration output controls both directions. Negative acceleration can take a Neuraling through rest into reverse. No reverse trigger, avoidance routine, extra sensors or extra brain inputs were added. Velocity is limited to -60 through +200 world units per second. Input 2 is signed velocity divided by 200, so full reverse gives -0.30 and forward signals retain the old scale. Acceleration remains 400 and turning force remains 6.

Energy cost uses absolute speed. The slow penalty now uses absolute speed below 10 in either direction. Reversing never marks a cell visited or earns an exploration bonus. A stopped Neuraling can eat, and a reversing one cannot. Steering penalty, architecture, mutation and pass thresholds are unchanged. An old controller that held negative acceleration to stay stopped can initially back away from food. Watch starvation alongside collisions.

Diagnostic velocities in collisions.csv are signed. Average impact speed uses magnitude. A brake command opposes the direction of travel. Rear impacts may have no matching sensor ray since the sensors still cover the forward semicircle.

## Optional matched comparison on the family PC

After the first normal startup, open a second Command Prompt. Run this once to measure the immediate effect on the starting archive. It does not need a network port or stop the server, but the extra CPU work may slow training.

    cd /d C:\NeuralingsLabRuntime
    NeuralingsCompare.exe

The tool runs each frozen brain on the same 20 standard seeds twice for up to 600 simulated seconds per trial. Only the minimum velocity differs. Each run writes a new MovementComparison-N folder containing source.v1, pairs.csv and summary.csv. Look at the ALL row for survival gains and losses, collisions, starvation, feeding, trials using reverse and reverse impacts. The comparison does not promote brains or change training. For a later cohort, pass the path to a completed checkpoint's candidates.v1 as the first argument.

The paired test measures the immediate effect on fixed brains. Use several later independent checkpoints to judge whether the population learns to use reverse effectively. The first reference measurements were 47.05% survival and 45.85% collisions for standard World 660, and 54.1% survival for independent World 650. Compare like cohorts and check for changes in starvation as well as collisions.
