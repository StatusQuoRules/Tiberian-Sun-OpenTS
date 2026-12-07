---
title: Keep more frequent autosaves
category: feature
release: 0.2.0
targets:
- type: format
  id: save-games
  effect: changed
credit:
- StatusQuoRules
---

Campaign and skirmish autosaves now rotate through twenty files each instead of five. The default interval is 3600 frames instead of 10800; an existing explicit interval remains in effect until its setting is changed.
