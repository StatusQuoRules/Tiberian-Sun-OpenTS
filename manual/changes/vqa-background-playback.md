---
title: Keep VQA movies playing when switching away
category: fix
release: 0.2.0
targets:
- type: format
  id: vqa
  effect: changed
credit: [StatusQuoRules]
---

VQA playback could pause on focus loss even when the settings allowed the game to run in the background. Full-screen movies and radar transmissions now honor `SimulateWhileUnfocused=yes`.
