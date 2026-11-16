# CPU boost

State on 2026-11-16. Machine: 83GH, stock kernel 7.3.4, cpufreq driver `scmi`, governor `schedutil`.

Claims are marked **measured** (observed on the machine), **read** (from source code, specifications or another project) or **inferred**.

## Summary

The X1P42100 has a single-core boost to 3.4176 GHz, on CPUs 4 to 7 only. Linux exposes it but leaves it off. When it is turned on, one busy thread on CPUs 4 to 7 runs about 3 to 4 % faster. Work spread over several cores gains nothing. Nothing in this repository turns boost on.

- **The gain is small.** One thread on CPU 4 went from about 3.24 GHz to 3.31–3.37 GHz. **Measured.**
- **It only applies to one core at a time.** With a second core busy in the same cluster, or with all cores busy, everything runs at 3.24 GHz whether boost is on or off. **Measured.**
- **Writing 0 does not fully turn it off again.** Once boost has been on, CPUs 4 to 7 keep boosting after `boost` is set back to 0. **Measured.** The workaround is under [Turning it off](#turning-it-off).
- **Two frequency readouts are wrong** about the clock above 3.2448 GHz. Only the cycle counter gives the real clock (see [Measuring](#measuring)). **Measured.**

## What the chip offers

Qualcomm rates the X1P-42-100 at 3.2 GHz with all cores loaded and 3.4 GHz for a single core. It has no "Dual Core Boost" to 4 GHz or more, unlike the X1E-80-100 and X1E-84-100. **Read**, from Qualcomm's specification as reproduced by [VideoCardz](https://videocardz.com/newz/qualcomm-introduces-8-core-snapdragon-x-plus-x1p-42-100-sku-with-1-7-tflops-gpu) and [CNX Software](https://www.cnx-software.com/2024/09/09/qualcomm-snapdragon-x-plus-8-core-a-4ghz-octa-core-processor-for-entry-level-copilot-pcs-and-laptops/).

The 8 cores are two clusters of 4, and Linux has one cpufreq policy per cluster. **Measured.**

| Policy | CPUs | Frequencies | Boost frequency |
|---|---|---|---|
| `policy0` | 0 to 3 | 710.4 MHz to 3244.8 MHz, 12 steps | none |
| `policy4` | 4 to 7 | 710.4 MHz to 3244.8 MHz, 12 steps | 3417.6 MHz (`scaling_boost_frequencies`) |

- The firmware reports the frequency steps over SCMI. The kernel marks a step as turbo when it is above the firmware's sustained frequency for that cluster. **Read**, from `drivers/firmware/arm_scmi/perf.c` (Linux 6.9). In the OPP table in debugfs (`/sys/kernel/debug/opp/cpu4/`), only 3417.6 MHz has `turbo` set. **Measured.**
- At every boot the kernel logs `[Firmware Bug]: Failed to add opps_by_lvl at 3244800 for NCC1 - ret:-16`, twice. **Measured.** It means the firmware lists the 3244.8 MHz level twice for CPUs 0 to 3. **Read**, from the error path in `perf.c`. Johan Hovold reported the same kind of message for the boost level on the X1E80100 CRD ([linux-arm-msm](https://www.spinics.net/lists/linux-arm-msm/msg202897.html)). That the duplicate is where a boost level would be for CPUs 0 to 3, and that it does no harm, is **inferred**.
- Boost has been off by default since Linux 6.15. Viresh Kumar's commit 11847a5c1265 ("cpufreq: scmi: Set .set_boost directly") leaves it to the user, "as ideally the boost frequencies must be used only when really required". From 6.9 to 6.14 it was on. **Read.** On 7.3.4, the global `/sys/devices/system/cpu/cpufreq/boost` and both policies' `boost` read 0 after boot. **Measured.**

## Measured effect

A single-threaded bash loop, pinned with `taskset`. The clock is from the cycle counter, as described under [Measuring](#measuring). The idle runs had a load average under 2. The loaded runs were during a kernel build (load average about 20, hottest sensor at about 91 °C). **Measured**, all on 2026-11-16.

| Run | Boost off | Boost on |
|---|---|---|
| One thread on CPU 4, idle machine | 3.21–3.24 GHz, 2.56–2.58 s | 3.33–3.37 GHz, 2.46–2.49 s |
| One thread on CPU 0, idle machine | 3.23 GHz | 3.24 GHz |
| One thread on CPU 4 for 30 s, idle machine | not run | 3.31–3.37 GHz throughout, hottest sensor 47–49 °C |
| One thread each on CPUs 4 and 5, idle machine | not run | 3.24 GHz on both |
| One thread on CPU 4 during a kernel build | 3.24 GHz | 3.24 GHz |

- The firmware grants the boost step only while one core of CPUs 4 to 7 is busy. A second busy core in that cluster drops both to 3.24 GHz. **Measured.**
- Heat did not limit it: 30 s of boost raised the hottest sensor to under 50 °C, and the clock did not fall. Longer runs have not been tried. **Measured.**
- On average it ran below the full 3.4176 GHz. Background tasks briefly waking CPUs 5 to 7 and taking the cluster off the boost step would explain this. **Inferred**, not tested.
- The effect on battery life has not been measured.

## Turning it on

Boost is a sysfs switch. It does not survive a reboot.

```sh
echo 1 | sudo tee /sys/devices/system/cpu/cpufreq/boost
```

`/sys/devices/system/cpu/cpufreq/policy4/boost` does the same for CPUs 4 to 7 alone. Since CPUs 0 to 3 have no boost step, the two are equivalent on this machine. **Measured.** Afterwards `policy4`'s `cpuinfo_max_freq` and `scaling_max_freq` read 3417600.

To turn it on at every boot, a configuration can write the file through systemd-tmpfiles:

```nix
systemd.tmpfiles.rules = [ "w /sys/devices/system/cpu/cpufreq/boost - - - - 1" ];
```

This snippet has not been booted.

## Triggering it

The firmware only boosts a core in CPUs 4 to 7, and only while it is the only busy core in that cluster. A single-threaded task benefits when it runs there and CPUs 5 to 7 are idle or nearly so.

The scheduler does not steer tasks onto CPUs 4 to 7. Both clusters report a `cpu_capacity` of 1024, with boost on or off, and an unpinned single-threaded loop ran on CPU 1. **Measured.** To be sure a task gets the boost step, pin it:

```sh
taskset -c 4 some-single-threaded-command
```

Multi-threaded work, such as a kernel build, gains nothing: with several cores busy, the firmware runs CPUs 4 to 7 at 3.24 GHz either way. **Measured.**

## Turning it off

Writing 0 to `boost` after it has been 1 leaves `policy4`'s `scaling_max_freq` and `cpuinfo_max_freq` at 3417600. CPU 4 then still ran at 3.28 GHz with boost reading 0. **Measured.** Arm's "boost frequency QoS" series addresses the policy limits staying raised after boost is turned off ([v7](https://ratatoskr.run/lkml/2026/03/3480830/t)). **Read**; whether it fixes this case has not been checked.

To lower the limit again without rebooting, set the policy's maximum by hand. CPU 4 then ran at 3.23–3.24 GHz. **Measured.**

```sh
echo 0       | sudo tee /sys/devices/system/cpu/cpufreq/boost
echo 3244800 | sudo tee /sys/devices/system/cpu/cpufreq/policy4/scaling_max_freq
```

`cpuinfo_max_freq` stays at 3417600 until the next boot. **Measured.**

## Measuring

Only the CPU's cycle counter gives the real clock. Count cycles against the task's own run time, which stays correct even when other work shares the core:

```sh
sudo perf stat -e cycles,task-clock taskset -c 4 bash -c 'i=0; while (( i < 3000000 )); do (( i++ )); done'
```

Divide cycles by task-clock milliseconds to get kHz. `perf` is the `perf` package in nixpkgs. The `armv8_pmuv3` PMU is present. **Measured.**

Two frequency readouts in sysfs are wrong here. **Measured.**

- `cpuinfo_avg_freq` never goes above 3241631 kHz, which is 1023/1024 of 3244.8 MHz, even while the core is boosting. It reads the same value for both clusters under load. That it is capped at the scheduler's maximum frequency scale is **inferred**.
- `scaling_cur_freq` and `cpuinfo_cur_freq` for CPUs 4 to 7 report 3417600 under load even with boost off, while the cycle counter shows 3.24 GHz. The figure looks like the level requested from the firmware, not the clock it runs. **Inferred.**

## What other projects do

None of the reference projects turns boost on: x1e-nixos-config, the Surface Pro 11 Fedora project, Tokor0/x1p42100-nixos and the 83HL Ubuntu project. Nor do they tune the governor. **Read.**

- **power-profiles-daemon** runs here with its placeholder driver, which offers no performance profile and does not touch the CPU. **Measured.** Its main branch has a generic cpufreq driver that sets `boost` per profile, but only for the drivers on its allowlist, which holds only `apple-cpufreq`. **Read**, as of 2026-10.
- **tuned**'s CPU plugin has a `boost=` option that writes each policy's `boost` file, which works with any cpufreq driver. It ships no Snapdragon profile. **Read.**
