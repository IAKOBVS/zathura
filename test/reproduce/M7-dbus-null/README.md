# M7 - NULL D-Bus object dereference

`sc_exec` (`zathura/shortcuts.c:1826`) calls `zathura_dbus_get_name()`
unconditionally, but `zathura->dbus` is only created when the `dbus-service`
setting is enabled (`zathura/zathura.c:458-462`) and is cleared when the
window is disposed (`zathura/zathura.c:516`). `zathura_dbus_get_name()`
(`zathura/dbus-interface.c:163-167`) derives the instance private data from
that pointer, so with `zathura->dbus == NULL` it dereferences NULL.

Introduced by `89c47d10` ("Add $DBUS variable for exec", 2023-09-25).

## Reproduce

```sh
sh test/reproduce/run-all.sh   # once wired up
```

or build the repro as documented in `repro.c`. Before the fix:

```
calling zathura_dbus_get_name() with zathura->dbus == NULL
Segmentation fault (exit 139)
```

After the fix the getter returns NULL and prints `returned (null)`.

## Fix

`zathura_dbus_get_name()` returns NULL when the instance or its D-Bus object
is missing. Callers already tolerate that: `cmd_exec` guards on
`zathura->dbus != NULL`, and `sc_exec`'s
`girara_replace_substring(..., "$DBUS", NULL)` returns NULL, so the command
is not executed instead of crashing.
