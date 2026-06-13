# Phase 2A Desktop Scene V1

Date frozen: 2026-06-13

## Coordinate System

- Approximate scene size: 60 cm left-to-right by 50 cm top-to-bottom.
- Origin: top-left corner of the scene.
- Positive X direction: left to right.
- Positive Y direction: top to bottom.
- The reference photograph is interpreted after rotating it 90 degrees
  counterclockwise, placing the coordinator motherboard at the top.
- Coordinates below are approximate values inferred from the photograph and
  are intended to make the layout reproducible, not to claim centimeter-level
  measurement accuracy.

## Frozen Node Layout

| Port | Role | Node ID | Position | Approximate coordinate | Antenna orientation |
| --- | --- | ---: | --- | --- | --- |
| COM3 | Coordinator | - | Top | `(30, 6) cm` | Toward scene center |
| COM8 | Receiver | 3 | Left | `(15, 25) cm` | Toward scene center |
| COM5 | Receiver | 2 | Right | `(46, 18) cm` | Toward scene center |
| COM4 | Receiver | 1 | Bottom | `(38, 38) cm` | Toward scene center |

## Region Assignment

| Region | Scene location | Nearest receiver |
| --- | --- | --- |
| Door region | Left | COM8, node 3 |
| Activity region | Center and lower-center | COM4, node 1 |
| Bed region | Right | COM5, node 2 |

The central sensing area must remain empty during calibration. Cables may run
along the scene perimeter but must remain fixed after calibration. The boards,
motherboard, power strip, cables, and nearby objects are all part of the
environment baseline and must not move during an evidence capture.

## Reference

Operator-supplied placement photograph:

`D:\xwechat_files\wxid_3ak3hm4zd1n122_1de7\temp\RWTemp\2026-06\78087e9e9f1ad03a83f33d524b630dad\3a40f0c8ec842e6cde2f35dae6298f7f.jpg`

## Next Gate

With the scene empty and all nodes fixed, reset the coordinator and all three
receivers, then preserve a capture containing the 30-second calibration and at
least five minutes of post-calibration empty-scene operation.
