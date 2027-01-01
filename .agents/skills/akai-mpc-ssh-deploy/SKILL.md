---
name: akai-mpc-ssh-deploy
description: Install SynthyBoy or the Open MPC Plugin Manager on an MPC Key 61 or XL over SSH on request.
---

# Deploy to an Akai MPC over SSH

Only development tools that contact an MPC require SSH settings. Use developer mode and SSH keys. Never scan or guess passwords.

Keep a local file outside the checkout with one plain `NAME=user@address` line per device. Omit unused devices. For example, set `export MPC_DEVICES_FILE="$HOME/.config/synthyboy/devices.env"` and replace the example hosts in that file with your own SSH destinations.

```text
MPC_K61_HOST=root@key61.example.invalid
MPC_XL_HOST=root@xl.example.invalid
```

[Device lookup](../../../scripts/device_config.py) first checks the selected environment variable. Otherwise it reads the file named by `MPC_DEVICES_FILE` or, when unset, `devices.env` in the [device tools directory](../../../tools/mpc-device/README.md#build). A missing or duplicate key in the selected file stops lookup. Use `k61` (also `key61`) or `xl` with [device-env.sh](../../../scripts/device-env.sh).

| Device | Address variable | Arch | Plugin root |
|---|---|---|---|
| MPC Key 61 | `MPC_K61_HOST` | armv7 (arm32) | `/sdcard/VST2 Plugins/` |
| MPC XL | `MPC_XL_HOST` | aarch64 (arm64) | `/nvme/VST2 Plugins/` |

Check first:
```sh
host=$(bash scripts/device-env.sh k61) || exit 2
ssh -o BatchMode=yes -o ConnectTimeout=5 "$host" 'uname -a; ls "/sdcard/VST2 Plugins"'
```
If it does not answer: `ping`, then read the new address in the MPC (Settings -> WiFi).

## Install the Open MPC Plugin Manager (MPC OS 3.10.1+, https://open-mpc.github.io/install.html)
The `-mpc-sdk.zip` is universal (arm32 and arm64 `.so`). Download the current one from https://github.com/open-mpc/plugin-manager/releases, then:
```sh
unzip -o -q Plugin-Manager-G2-*-mpc-sdk.zip -d pm
cd pm && COPYFILE_DISABLE=1 tar cf - "OpenMPC - VST - Plugin Manager" | ssh -o BatchMode=yes "$host" 'f=$(mktemp /sdcard/.pm-XXXXXX) && cat > "$f" || exit 1; systemctl stop acvs && ! pidof MPC >/dev/null && tar xf "$f" -C "/sdcard/VST2 Plugins"; s=$?; systemctl start acvs || s=1; rm -f "$f"; exit $s'
```
This restarts the MPC application: save the project first. Use `tar | ssh`: the device has BusyBox and scp/rsync may be missing. XL: `/nvme` instead of `/sdcard`.

## Install the SynthyBoy package
Use the [device build and install guide](../../../docs/MPC.md#build). For an existing package, pass its `Safian - VST - SynthyBoy` folder to `scripts/k61-install.sh` or `scripts/xl-install.sh`. These restart the app, check that it stays up and keep the replaced installation (`--restore` swaps it back). Save work first and compare the installed module’s MD5. To copy folders of a device to this computer and compare every file, use `scripts/device-backup.sh k61|xl OUT_DIR PATH...` (it only reads on the device).

## After copying
- After manual copying restart the MPC application or device to discover the new plugin.
- Preferences -> Enhancements (Beta): Enable Enhancements and External Plugin Support must be ON.
- Plugin track -> plugin browser -> External Plugins -> "OpenMPC - VST - Plugin Manager". Its web UI: `http://<mpc-ip>:8080` on the same Wi-Fi.

## Rules
- Only your own devices on a network you control.
- Never write over an installed plugin while the MPC application runs: stop it first (`systemctl stop acvs`).
- Touch only the folder of the plugin you install under `VST2 Plugins/`; do not delete other plugins.
