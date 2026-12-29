# Neuralings Lab 8.7 | Candidate selection

Apply this source update to the root of your existing Phase 8.6 checkout. Keep the family PC server running during both builds. Close the laptop viewer before rebuilding. The server and viewer must both be updated because the validation message has changed.

## 1. Laptop

Use Command Prompt in the project root. Check git status before extracting so you can protect local changes. After extracting run

    powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1
    git status --short
    git add CMakeLists.txt PHASE87.md Networking/selection_stats.hpp Networking/validation_status.hpp Server/brain_collection.hpp Server/brain_library.hpp Server/main.cpp Server/selection.hpp Tests/selection_test.cpp Tests/validation_test.cpp Viewer/brain_library_ui.hpp Viewer/selection_ui.hpp Viewer/validation_ui.hpp
    git diff --cached --stat
    git commit -m "Phase 8.7 select historical, recent and diverse candidates"
    git push

Proceed when the build and tests pass. Keep the runtime Training folder and all brain data outside Git.

## 2. Family PC

From the cloned source folder run

    git pull --ff-only
    git submodule update --init --recursive
    powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 -ServerOnly

Once both builds pass, press Ctrl+C in the running server console. Wait for the process to exit. Back up the entire C:\NeuralingsLabRuntime\Training folder, including Validation and the frozen env-250/candidates.v1 containing #1224. Keep a copy of the previous executable for rollback. Close any open CSV files in Excel. Then run the normal upgrade commands in the source folder

    powershell -NoProfile -ExecutionPolicy Bypass -File .\DeployLab.ps1
    C:\NeuralingsLabRuntime\StartLab.cmd

No new population, reimport, manual recheck or separate trainer is needed. The live simulation resumes from its save. Verify the world number and validation group in the console. The cache fingerprint inputs have been left unchanged. Rebuilding with the same simulation source, compiler, configuration and dependencies should reuse the Phase 8.6 validation group. If the group changes, old files remain in their previous group and the dashboard begins a separate history. Never move cached results between different simulation configurations.

## 3. Laptop monitoring

    build\Release\NeuralingsViewer.exe FAMILY_PC_IP

Expand Candidate selection in Training & validation. Selection data starts after the first completed world. The existing 300-second scan period and world-end scan remain in effect. Scans save eligible observations. The server chooses the panel after every world, then freezes it for validation after each tenth world as before. Allow ten full worlds after installation to populate the rolling pool. The first window may be partial.

## Selection rules

- Up to 50 elite places go to distinct archived genomes in the current validation group. Passing brains rank first, then survival count, mean lifetime and training fitness. A historical brain can return even if it has left the current library. No individual ID is permanently pinned.
- Up to 30 recent places go to the highest training fitness among other eligible genomes seen in the last ten worlds, including the world just finished. The best observed fitness wins for repeated copies.
- Up to 20 experimental places use the largest minimum RMS weight distance from the already selected set. Untested candidates take precedence when they meet the 0.025 separation floor. Distance is updated after each choice. Exact genome and body duplicates are excluded from every group. Elite and recent seats permit closely related but distinct genomes.
- If places remain, reserves come from spare recent options clearing the distance test, then historical performers, then the prior panel. A short archive is possible when too few distinct candidates exist. A full archive can still have 100% reuse. No eligibility requirements are relaxed and artificial candidates are never generated.
- Evolution, breeding, neural architecture, movement, fitness, spawn safety, mutation, validation seeds and pass criteria are unchanged. Selection changes the sample being tested. Comparing raw average survival before and after the switch mixes candidate composition and evolution. A temporary decrease can reflect broader sampling.
- The fixed validation seeds now influence which historical brains remain elite. Before using successful candidates in production, run a separate holdout with new seeds that never influence selection.

## Reading the numbers

Admissions and removals compare the selected panel against the previous world by exact genome and body. Reuse compares each validation panel against all previously tested genomes in the same benchmark. The fully reused streak covers up to 100 recent checkpoints. Use the New evaluations trend for actual uncached candidate counts.

An observation is one living creature at one scan. Rejection reasons count the first failed check. Age, meals, accuracy and invalid counts may include the same creature on successive scans. Eligible genomes are deduplicated within each world. Capacity and similarity exclusions refer to the entire rolling pool after selection. The recent fitness floor is the lowest selected recent score. There is no single cutoff across the different groups. Mean RMS across selected pairs measures weight variation, which does not guarantee different behaviour.

The active validation group has a Selection87 folder. It stores initial.v1 (copy of the prior archive when present), activity.csv, slots-N.csv (ID, category and fitness per world) and rolling observed-N.dat files. The server writes the usual neuralings_brains.v1 format. Leave historical rankings.csv, candidates.v1, samples.txt and validated_brains.v1 in place. Back up all of Training together. For rollback stop the new server and restore the previous executable and matching Training backup.

## Verification

Tests exercise a full high-fitness archive, historical ranking, admission of lower-fitness new candidates, duplicate handling, ten-world expiry, restart, dashboard serialization, promotion and reuse. The controlled 100-brain scenario deliberately uses synthetic outcomes. Linux verification exercised the selector and validator, plus simulation tests with JSON persistence omitted from a temporary build. Run the included Windows build and CTest suite on both machines to check integration, JSON persistence and the Windows toolchain. The SDL/ImGui display and LAN connection also need a live check.
