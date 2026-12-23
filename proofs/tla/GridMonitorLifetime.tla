---- MODULE GridMonitorLifetime ----
\* Bounded lifetime model of the monitor "items-changed" handler (M15).
\* zathura/zathura.c connects the handler to the GdkDisplay monitor
\* GListModel with zathura as user data (:234-236). cb_destroy sets
\* session->gtk.window = NULL (callbacks.c:41-44) and zathura_free disconnects
\* only while that window pointer is non-NULL (:500-505). The display's model
\* outlives both, so an items-changed after zathura is freed runs
\* cb_monitors_changed (callbacks.c:323) on a dangling pointer.
EXTENDS Integers, TLC

CONSTANTS MaxEvents

VARIABLES connected, window_alive, zathura_alive, events

vars == <<connected, window_alive, zathura_alive, events>>

Init ==
  /\ connected = FALSE
  /\ window_alive = TRUE
  /\ zathura_alive = TRUE
  /\ events = 0

\* connected during zathura_init, while zathura and its window are alive
Connect ==
  /\ zathura_alive
  /\ ~connected
  /\ connected' = TRUE
  /\ UNCHANGED <<window_alive, zathura_alive, events>>

\* cb_destroy on a genuine destroy: the window is gone and the stored pointer
\* is NULLed
DestroyWindow ==
  /\ zathura_alive
  /\ window_alive
  /\ window_alive' = FALSE
  /\ UNCHANGED <<connected, zathura_alive, events>>

\* zathura_free: the disconnect is guarded by the (now possibly NULL) window
FreeZathura ==
  /\ zathura_alive
  /\ connected' = IF window_alive THEN FALSE ELSE connected
  /\ zathura_alive' = FALSE
  /\ UNCHANGED <<window_alive, events>>

\* the display's monitor model emits items-changed; it outlives the window
\* and zathura, so it fires whenever the handler is still connected
MonitorEvent ==
  /\ connected
  /\ events < MaxEvents
  /\ events' = events + 1
  /\ UNCHANGED <<connected, window_alive, zathura_alive>>

Next == Connect \/ DestroyWindow \/ FreeZathura \/ MonitorEvent

Spec == Init /\ [][Next]_vars

\* the handler must never stay armed after zathura is freed: its user data is
\* dangling, so the next items-changed is a use-after-free
HandlerSafe == connected => zathura_alive
====
