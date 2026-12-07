---
title: Advance the music playlist in the background
category: fix
release: 0.2.0
targets:
- type: system
  id: music
  effect: changed
credit: [StatusQuoRules]
---

With `SimulateWhileUnfocused=yes`, music could fall silent while the game was in the background. Tracks now keep playing and the playlist advances when each track ends.
