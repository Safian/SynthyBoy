---
name: akai-mpc-ssh-deploy
description: Install or update plugins (the Open MPC Plugin Manager, the SynthyBoy package) on an Akai MPC Key 61 or MPC XL over Wi-Fi SSH. Use whenever something has to be put on the MPC (deploy, install on the MPC, plugin manager).
---

# Deploy to an Akai MPC over SSH

Prerequisite: SSH key login to the device (developer mode on, no password). Addresses come from DHCP and can change: keep them in `MPC_K61_HOST` / `MPC_XL_HOST` (`user@address`; `scripts/device-env.sh` reads them from the environment or `${MPC_TOOLS}/devices.env`). Do not scan the network or guess passwords; key login only.

| Device | Address variable | Arch | Plugin root |
|---|---|---|---|
| MPC Key 61 | `MPC_K61_HOST` | armv7 (arm32) | `/sdcard/VST2 Plugins/` |
| MPC XL | `MPC_XL_HOST` | aarch64 (arm64) | `/nvme/VST2 Plugins/` |

Check first:
```sh
ssh -o BatchMode=yes -o ConnectTimeout=5 "$MPC_K61_HOST" 'uname -a; ls "/sdcard/VST2 Plugins"'
```
If it does not answer: `ping`, then read the new address in the MPC (Settings -> WiFi).

## Install the Open MPC Plugin Manager (MPC OS 3.10.1+, https://open-mpc.github.io/install.html)
The `-mpc-sdk.zip` is universal (arm32 and arm64 `.so`). Download the current one from https://github.com/open-mpc/plugin-manager/releases, then:
```sh
unzip -o -q Plugin-Manager-G2-*-mpc-sdk.zip -d pm
cd pm && tar cf - "OpenMPC - VST - Plugin Manager" | ssh -o BatchMode=yes "$MPC_K61_HOST" 'cd "/sdcard/VST2 Plugins" && tar xf -'
ssh "$MPC_K61_HOST" 'rm -f "/sdcard/VST2 Plugins/._"*'   # macOS AppleDouble files
```
Use `tar | ssh`: the device has BusyBox and scp/rsync may be missing. XL: `/nvme/VST2 Plugins`.

## Install the SynthyBoy package
Build `scripts/build-mpc.sh --arch arm32` (Key 61) or `--arch arm64` (XL); `--arch all` only for a release (see `docs/MPC.md`). The package folder is `Safian - VST - SynthyBoy`. Copy it the same way into `VST2 Plugins/`, or use `scripts/k61-install.sh` / `scripts/xl-install.sh`. Compare the md5 of the `.so` after copying.

## After copying
- A new plugin appears only after the MPC application restarts (`docs/MPC.md`, "Known host behaviour"): restart the app over SSH or restart the MPC.
- Preferences -> Enhancements (Beta): Enable Enhancements and External Plugin Support must be ON.
- Plugin track -> plugin browser -> External Plugins -> "OpenMPC - VST - Plugin Manager". Its web UI: `http://<mpc-ip>:8080` on the same Wi-Fi.

## Rules
- Only your own devices on a network you control.
- Touch only the folder of the plugin you install under `VST2 Plugins/`; do not delete other plugins.
