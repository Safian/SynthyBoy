#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Run a checked sequence on one MPC. Example: xl open:voice photo:before voice:331,285,0,45 snapshot:after."""
import argparse
import json
import re
import subprocess
import sys
import time
from pathlib import Path

from workspace_path import find
from screen_capture import DEVICES, directory_lock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts/xl-ui-test'))
from device import Key61, XL, is_select_drawer, navigate
from inventory import inventory


def route(device, steps, out):
    host = subprocess.check_output(['bash', str(ROOT / 'scripts/device-env.sh'), device], text=True).strip()
    dev = (XL if device == 'xl' else Key61)(host, '/tmp')
    out.mkdir(parents=True, exist_ok=True)
    for step in steps:
        action, _, value = step.partition(':')
        state = {} if action in ('photo', 'wait') or action.startswith('frame=') else dev.status()
        print(state.get('view'), state.get('page_top'), step, flush=True)
        if action == 'open':
            tabs = inventory(ROOT / 'skin/TUI.json')[0]
            for _ in range(2):
                navigate(dev, tabs, value)
                # A bank switch can briefly report the target before settling on a neighbour.
                time.sleep(0.6)
                current = dev.status()
                if current.get('view') == value and current.get('state') == 'visible':
                    break
            else:
                raise ValueError(f'Navigation did not settle on {value}')
        elif action in ('photo', 'snapshot'):
            if not re.fullmatch(r'[A-Za-z0-9_-]+', value):
                raise ValueError('Provide a simple evidence name')
            if action == 'photo':
                dev.image().save(out / (value + '.png'))
            else:
                data = dict(status=state, **dev.snapshot(display=True))
                (out / (value + '.json')).write_text(json.dumps(data))
        elif action == 'wait':
            time.sleep(float(value))
        elif action == 'status':
            print(json.dumps({k: state.get(k) for k in ('view', 'state', 'page_top', 'choice_list_open', 'page_q_slots')}))
        else:
            if action.startswith('frame='):
                from PIL import Image, ImageChops
                ref = action[6:]
                if not re.fullmatch(r'[A-Za-z0-9_-]+', ref):
                    raise ValueError('Expected a reviewed frame name')
                with Image.open(out / (ref + '.png')) as before:
                    if ImageChops.difference(before.convert('RGB'), dev.image().convert('RGB')).getbbox():
                        raise ValueError('Frame changed since review')
            elif action == 'drawer':
                if not is_select_drawer(dev.image()):
                    raise ValueError('Expected the SELECT drawer')
            elif state.get('view') != action or state.get('state') != 'visible':
                raise ValueError('Unexpected view, stopped before touching the screen')
            points = [int(n) for n in value.split(',')]
            if len(points) == 3:
                dev.gesture(*points[:2], hold=points[2])
            elif len(points) in (2, 4):
                dev.gesture(*points)
            else:
                raise ValueError('Use view:x,y[,hold_ms] or view:x,y,dx,dy')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('device', choices=DEVICES)
    parser.add_argument('steps', nargs='+')
    parser.add_argument('--out', type=Path, default=ROOT / 'build/mpc-session')
    args = parser.parse_args()
    with directory_lock(find('mpc-tools') / DEVICES[args.device][3]):
        route(args.device, args.steps, args.out)


if __name__ == '__main__':
    main()
