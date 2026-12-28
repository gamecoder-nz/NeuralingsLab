# Neuralings Lab 8.6 | Spawn safety and validation

Apply this update to the root of the existing Neuralings Lab Git checkout. Review local changes before overwriting edited files. The patch leaves parameters, fitness, neural architecture, training interval and pass thresholds untouched. Keep the current server running until both builds pass.

## Laptop

Close your viewer before building. From Command Prompt in the project root, after extracting the patch, run

    powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1
    build\Release\test_spawn.exe
    git status --short
    git add CMakeLists.txt PHASE86.md Core/neuraling.hpp Core/world.cpp Core/world.hpp Networking/validation_status.hpp Server/main.cpp Server/validation.hpp Server/recheck.hpp Tests/rotation_test.cpp Tests/spawn_test.cpp Tests/validation_test.cpp Viewer/validation_ui.hpp
    git diff --cached --stat
    git commit -m "Check braking space at spawn and report validation by seed"
    git push

The spawn test prints changed headings and original braking outcomes per benchmark seed. Zero for the original delayed brake hit tick means no collision before stopping. The final totals include 100 seeds. RNG distributions can vary between build platforms. Check the Windows results for seed 731010.

## Family PC

In the cloned source directory run

    git pull --ff-only
    git submodule update --init --recursive
    powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -ServerOnly

After the tests pass, stop the old training server with Ctrl+C. Wait for Final save complete and back up the whole runtime Training folder including Validation. Leave it in its original location. Then run

    powershell -NoProfile -ExecutionPolicy Bypass -File .\DeployLab.ps1
    cd /d C:\NeuralingsLabRuntime
    NeuralingsServer.exe --recheck-240

This is a normal server launch with an extra startup check. It loads the current save and queues the old World 240 candidate archive in a new validation group. It does not rewind the live simulation. It requires a save past World 240 and exactly one matching source under Training/Validation. The source must have the original history row (100 brains, 2,000 trials, 433 survived, 1,459 collisions and 108 starvations), rankings and candidates.v1. It copies only the frozen candidates. The new results folder is separate and no prior trial cache is imported. Repeating this option leaves an existing World 240 job alone. For subsequent launches use StartLab.cmd. If the source is missing or ambiguous, normal startup still works. Preserve the original folder for investigation.

If the optional import cannot find the source, you can also run the standalone trainer from the family PC source folder using the exact archived candidates.v1 path. Use a new output folder. Standalone results are separate from the dashboard.

    build\Release\NeuralingsTrainer.exe "FULL_PATH_TO_ORIGINAL_ENV_240\candidates.v1" --output World240Checked

## Laptop monitoring

    build\Release\NeuralingsViewer.exe FAMILY_PC_IP

Upgrade both ends. The validation panel uses a revised payload. In the new history the record covers that validation group. Trends show the latest 100 checks. Top 10 uses all brains when fewer than ten are present. The latest seed table shows survival percent and counts of collisions, starvation and first-second collisions. Early cases are included in Hits. Each validation writes results/seeds.csv, trials.csv, rankings.csv and validated_brains.v1. Find the new validation group in the startup log. Compare env-240/results/seeds.csv with the original 100 collisions within one second on 731010. The same brain weights are used, so a change in this replay measures changed test conditions. Use this replay as the baseline for later checkpoints.

## What changed

Fresh spawns, replacements, rotations and isolated trials check a straight swept path against wrapped solid cells. The default margin allows 0.15 seconds at starting speed and full braking at 400 units/s² from 100 units/s. Centre travel is 27.5 units plus a conservative six-unit body margin. A clear original heading stays unchanged. Otherwise the algorithm checks the nearest alternative headings in 11.25 degree increments and only relocates when none work. No extra draws affect food or terrain. This assumes a zero minimum speed, positive acceleration and the existing triangular shape. Loaded agents keep their saved positions. No steering assistance, invulnerability or filtered deaths are applied after spawn.

A safe control path does not mean the brain will choose it. The old-start diagnostic samples 21 constant steering inputs with immediate full braking. It cannot rule out every other manoeuvre. The test also independently simulates delayed straight braking for every corrected start. Regression checks compare terrain, food and next RNG value with the old generator. No production brain weights are included in the ZIP.
