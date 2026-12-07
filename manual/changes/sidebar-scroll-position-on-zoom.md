---
title: Keep all build entries reachable after zooming out
category: fix
release: 0.2.0
targets:
- type: system
  id: sidebar
  effect: changed
credit: [StatusQuoRules]
---

Zooming out with the sidebar already scrolled could hide earlier build entries even when the strip had room for them all. The strip now adjusts its scroll position to fit the new row count.
