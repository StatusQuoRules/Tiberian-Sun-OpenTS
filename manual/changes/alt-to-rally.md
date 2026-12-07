---
title: Honor the AltToRally setting
category: fix
release: 0.2.0
targets:
- type: key
  id: AltToRally
  effect: added
credit: [StatusQuoRules]
---

Production buildings previously required Alt to assign a rally point even with `AltToRally=no`. That setting now allows a plain ground click; `yes` or an omitted setting retains the Alt requirement.
