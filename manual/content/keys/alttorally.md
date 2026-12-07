---
key: AltToRally
summary: Requires the force-move modifier when assigning a production building rally point on the ground.
when_omitted:
  kind: context-dependent
  note: Defaults to yes each time settings are loaded.
---

Set `AltToRally=no` in `[Options]` of `SUN.INI` to assign rally points by selecting a production building and clicking valid ground without holding Alt. `yes` requires the force-move modifier, which is Alt by default. Restart the game after editing the file.

This applies to buildings that produce infantry, vehicles, or aircraft. Existing terrain and reachability checks still apply. Clicking another selectable object still selects it; Shift selection and waypoint controls keep their existing precedence.
