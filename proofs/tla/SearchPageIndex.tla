---- MODULE SearchPageIndex ----
\* Bounded model of the wrap arithmetic in search_page_index()
\* (zathura/utils.c:832): walk `MaxI` steps in direction `step` over a
\* document of `N` pages and check the result is always the closed form
\* (start + step * i) modulo N, always in range, and periodic with N.
EXTENDS Integers, TLC

CONSTANT N, MaxI

ASSUME N \in 1..16
ASSUME MaxI \in 1..64

VARIABLES start, step, page, i

vars == <<start, step, page, i>>

Init ==
  /\ start \in 0..(N - 1)
  /\ step \in {-1, 1}
  /\ page = start
  /\ i = 0

Next ==
  /\ i < MaxI
  /\ page' = (page + step + N) % N
  /\ step' = step
  /\ start' = start
  /\ i' = i + 1

Spec == Init /\ [][Next]_vars

\* closed form, offset by N * MaxI so the numerator is never negative
\* (TLA+ modulo of a negative number is not what we want to rely on)
Closed == (start + step * i + N * MaxI) % N

InRange == page \in 0..(N - 1)

MatchesClosedForm == page = Closed

\* after a full turn the position repeats: period N
Periodic == i >= N => page = (start + step * (i % N) + N * MaxI) % N
====
