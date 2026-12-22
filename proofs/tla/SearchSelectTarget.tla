---- MODULE SearchSelectTarget ----
\* Bounded model of search_select_target() (zathura/utils.c:870-930).
\* Each page p is a triple << num_results, visited, current >>:
\*   num_results \in 0..MaxResults, visited \in BOOLEAN,
\*   current \in 0..MaxResults (out-of-range is legal input; the code
\*   guards cur >= 0 && cur < len).
\* The module enumerates every input state and computes the function result,
\* then checks the documented selection properties. Because Next changes
\* nothing, every invariant is checked on all Init states (a total check).
EXTENDS Integers, TLC

CONSTANT N, MaxResults

ASSUME N \in 1..5
ASSUME MaxResults \in 1..3

PageStates == (0..MaxResults) \X BOOLEAN \X (0..MaxResults)

VARIABLES pages, current, diff, new_search, result

vars == <<pages, current, diff, new_search, result>>

\* wrap in a non-negative way (TLA+ % of a negative is not what we want)
ModPage(p, d, dist) == (p + d * dist + N * N) % N

\* nearest distance in the given set, or "no match"
First(S) ==
  IF S = {}
  THEN [ok |-> FALSE, page |-> 0, idx |-> 0]
  ELSE LET d == CHOOSE d \in S : \A e \in S : d <= e
       IN [ok |-> TRUE,
           page |-> ModPage(current, diff, d),
           idx |-> IF diff = 1 THEN 0 ELSE pages[ModPage(current, diff, d)][1] - 1]

HasUnvisited(p) == pages[p][1] > 0 /\ pages[p][2] = FALSE
HasMatch(p) == pages[p][1] > 0

UnvisitedDists == {dist \in 1..N-1 : HasUnvisited(ModPage(current, diff, dist))}
MatchDists == {dist \in 1..N-1 : HasMatch(ModPage(current, diff, dist))}

Pick(p) == [ok |-> TRUE, page |-> p, idx |-> IF diff = 1 THEN 0 ELSE pages[p][1] - 1]

Select ==
  IF new_search THEN
    IF HasUnvisited(current) THEN Pick(current)
    ELSE
      LET u == First(UnvisitedDists)
          m == First(MatchDists)
      IN IF u.ok THEN u
         ELSE IF m.ok THEN m
         ELSE IF HasMatch(current) THEN Pick(current)
         ELSE [ok |-> FALSE, page |-> 0, idx |-> 0]
  ELSE
    LET len == pages[current][1]
        cur == pages[current][3]
        cont == First(UnvisitedDists)
    IN IF len > 0 /\ cur < len THEN
         IF (diff = 1 /\ (cur < len - 1 \/ N = 1)) \/ (diff = -1 /\ (cur > 0 \/ N = 1))
         THEN [ok |-> TRUE, page |-> current,
               idx |-> IF diff = 1 THEN (cur + 1) % len ELSE (cur - 1 + len) % len]
         ELSE cont
       ELSE cont

Init ==
  /\ pages \in [0..N-1 -> PageStates]
  /\ current \in 0..N-1
  /\ diff \in {-1, 1}
  /\ new_search \in BOOLEAN
  /\ result = Select

Next == UNCHANGED vars

Spec == Init /\ [][Next]_vars

\* distance from current to p in the search direction
Dist(p) == IF diff = 1 THEN (p - current + N) % N ELSE (current - p + N) % N

\* P1: a successful result names a page with matches and an in-range index
Soundness ==
  result.ok => /\ result.page \in 0..N-1
               /\ pages[result.page][1] > 0
               /\ result.idx \in 0..(pages[result.page][1] - 1)

\* P2: a new search prefers the current page while it has unvisited matches
PrefersCurrent ==
  new_search /\ HasUnvisited(current)
  => /\ result.ok
     /\ result.page = current
     /\ result.idx = (IF diff = 1 THEN 0 ELSE pages[current][1] - 1)

\* P3: a new search never falls back to a visited page while an unvisited
\*     page with matches exists somewhere
NewSearchUsesUnvisited ==
  (new_search /\ (\E dist \in 1..N-1 : HasUnvisited(ModPage(current, diff, dist))))
  => /\ result.ok
     /\ HasUnvisited(result.page)

\* P4: a new search finds something whenever any page has matches
NewSearchFindsMatch ==
  (new_search /\ (\E p \in 0..N-1 : HasMatch(p))) => result.ok

\* P5: a continuation that leaves the current page never falls back to a
\*     visited page while an unvisited page with matches exists
ContinuationUsesUnvisited ==
  ((~new_search) /\ (\E dist \in 1..N-1 : HasUnvisited(ModPage(current, diff, dist))))
  => result.ok

\* P6: the chosen page is the nearest in the search direction among the
\*     unvisited pages with matches (nothing closer is unvisited)
Nearest ==
  result.ok =>
    \A dist \in 1..N-1 :
      (dist < Dist(result.page)) => ~HasUnvisited(ModPage(current, diff, dist))

====
