# Neuralings Lab

A standalone C++20 training project for a family PC and a laptop. One headless server owns the world and a background validation thread. The laptop viewer can disconnect without interrupting either task. The separate trainer executable is optional for manual checks. There are no predators or permanent-world server in this project.

## First build on the laptop

Use a new directory. Keep your existing source and runtime as a fallback. You need Git, PowerShell, Visual Studio with the Desktop development with C++ workload, and CMake 3.24 or later with a generator matching your Visual Studio version. Run these commands from the extracted project root in Command Prompt.

    powershell -NoProfile -File .\SetupDependencies.ps1
    powershell -NoProfile -File .\Build.ps1

Setup initialises Git if necessary and adds pinned Eigen, nlohmann/json, standalone Asio, SDL3 and Dear ImGui submodules. Internet access is needed. Build selects an installed Visual Studio x64 generator and runs CTest in Release. Use a new build folder if switching generators. Check Core/parameters.hpp against your running project before importing a world. The included defaults are 500 agents, 300 food, 1500 by 700, cell size 20 and 10% obstacle chance. Match your own world dimensions, population, neural and fitness settings. Brain layout is 13-17-3 with two unused inputs. Saves from other layouts need conversion.

## Publish to GitHub from the laptop

Use a new empty GitHub repository. Substitute the real remote URL. Review staged files. Runtime folders, save files, CSVs and brain archives stay out of Git.

    git add .
    git status
    git commit -m "Start Neuralings Lab with automated validation"
    git branch -M main
    git remote add origin YOUR_REPOSITORY_URL
    git push -u origin main

## First installation on the family computer

From a new source location, separate from C:\NeuralingsLabRuntime, run

    git clone --recurse-submodules YOUR_REPOSITORY_URL NeuralingsLab
    cd NeuralingsLab
    powershell -NoProfile -File .\Build.ps1 -ServerOnly

Leave the previous training server running until the build and tests succeed. Then press Ctrl+C in the previous port 5051 server and wait for Final save complete. Back up the old Training folder. For continuity use

    powershell -NoProfile -File .\DeployLab.ps1 -ImportTraining "C:\NeuralingsTraining\Training"
    C:\NeuralingsLabRuntime\StartLab.cmd

This copies the entire old Training directory once. The old files stay intact. The launcher sets the working directory. Verify the console environment number and candidate count. Previous manual reports are separate and do not appear in the new dashboard. The original port 5050 server is unnecessary.

For a new random population instead of importing, use an unused destination and these first-launch commands

    powershell -NoProfile -File .\DeployLab.ps1 -Fresh
    cd /d C:\NeuralingsLabRuntime
    NeuralingsServer.exe --new

Use StartLab.cmd for all subsequent launches. The server refuses to start without an existing save unless --new is explicit. --new refuses a nonempty Training folder. Add --realtime to the executable command to slow the simulation to approximately real time. Stop with Ctrl+C. After a reboot, start the launcher again. This is a console application. The PC must stay awake.

## Connect from the laptop

    build\Release\NeuralingsViewer.exe FAMILY_PC_IP

Port 5051 is the default. Allow inbound TCP 5051 for the new executable on the trusted Private network only, scoped to the laptop. For example, in elevated PowerShell on the family PC, replacing LAPTOP_IP with its actual LAN address

    New-NetFirewallRule -DisplayName "Neuralings Lab" -Direction Inbound -Action Allow -Protocol TCP -LocalPort 5051 -Program "C:\NeuralingsLabRuntime\NeuralingsServer.exe" -Profile Private -RemoteAddress LAPTOP_IP

The viewer protocol permits control commands without authentication. Never expose it to the public internet. If connection fails use Test-NetConnection FAMILY_PC_IP -Port 5051 from laptop PowerShell. Relaunch the viewer after a disconnect.

The Training & validation panel shows progress, queued jobs, the next checkpoint, unique promoted count, recent outcomes and the last 100 checkpoints. Reopen it from Server. Server shows the current environment, speed and estimated real time remaining. Pause stops live evolution, while already queued trials continue.

## Updates

On the laptop build, test, commit and push your changes. On the family computer run from the cloned source directory

    git pull --ff-only
    git submodule update --init --recursive
    powershell -NoProfile -File .\Build.ps1 -ServerOnly

Stop the running server with Ctrl+C and wait for its final save. For upgrades omit both initialisation switches.

    powershell -NoProfile -File .\DeployLab.ps1
    C:\NeuralingsLabRuntime\StartLab.cmd

## Experiment rules

Core/training_parameters.hpp contains compile-time controls. Rebuild after edits. Rotation occurs every 1,800 simulated seconds. The current brains carry forward, with new positions, IDs, food, terrain and individual statistics. Breeding runs between rotations. Every 300 simulation seconds and before rotation, up to 100 candidates are retained by fitness and genetic diversity. Eligibility requires age 500 seconds, at least 10 good meals and 95% feeding accuracy.

At the END of worlds 10, 20, 30 and so on, the server freezes the current archive. If resumed in world 30, the first job happens as 31 starts. No eligible brains means that checkpoint is skipped. A background worker processes frozen archives in order, using isolated single-agent worlds and thread-local random numbers. Training continues. The worker never inserts tested brains into the live population.

Default benchmark per brain is 20 seeds starting at 731001, each up to 600 simulated seconds at 60 Hz. Require at least 16 survivals, at least 18 trials with a good meal and 90% correct meals overall. These thresholds apply to each brain separately. Exactly matching neural weights and body settings reuse previous trial outcomes within the same validation group. Reused trials count toward the reported totals and are not independent new evidence. Before deploying a creature, confirm it with different seeds. For example, from a separate working directory with a copy of the manual trainer and candidate archive

    NeuralingsTrainer.exe candidates.v1 --seed 831001 --output Holdout1

## Data and recovery

Training contains neuralings_save.json, neuralings_brains.v1 and neuralings_statistics.csv. Save occurs every five wall-clock minutes, at rotation and on clean stop. Previous world and candidate archive versions are retained as .bak when replaced. Keep independent off-device backups. RNG state, visited cells and some timers are absent from legacy saves, so resume is not a bit-for-bit replay.

Training/Validation contains a group directory printed by the server. Its name depends on Core and validation source, compiler, Eigen version header and build configuration. Changing these starts a separate history. For other changes such as custom compiler flags, use a new runtime folder. Within each group

- settings.txt records thresholds, seeds and world settings.
- env-N/candidates.v1 is an immutable backup and queue entry.
- env-N/results contains trials.csv, rankings.csv, samples.txt and validated_brains.v1 for that run.
- history.csv contains all completed checkpoints. validated.csv indexes each unique qualifying genome by its first passing archive and brain ID. Keep these archives with the index. There is no 100-brain limit across runs.
- Interrupted jobs restart from the beginning on next launch. Completed jobs rebuild the indexes and cache from samples.txt and the frozen archives. Do not edit them. Publishing uses a temporary directory and rename. Close CSVs in Excel before publication to avoid file locks. If errors are reported, inspect console output and disk space. Failed jobs with intact candidate files are retried on restart.

Checkpoint archives accumulate. Monitor disk space, queue depth and the number of reused brains. Results from an unchanged library can remain flat even as the live population evolves. Historical checkpoints live on disk and the in-memory lookup grows with unique candidates.

## Verification

The test suite includes world save/load, rotation, statistics, archive, countdown, network protocol and background validation checks. The last test uses controlled trial outcomes for promotion and duplicate handling, then runs two synthetic genomes through real simulated trials. The Linux development check exercised the simulation without JSON persistence, the queue and reports, protocol, statistics, archive and timer. Windows CMake, PowerShell, SDL/ImGui, Asio and JSON round trips require verification on the target machines.
