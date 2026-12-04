namespace PartyUnanimous
-- The roster contains one identity per admitted seat. Its membership is
-- frozen for this proposal. A radio disconnect changes no ballot state.
inductive Ballot | openVote (remaining : List Nat) | declined | granted
  deriving DecidableEq
def cast : Ballot → Nat → Bool → Ballot
  | .openVote remaining, voter, yes =>
    if voter ∈ remaining then
      if yes then
        let rest := remaining.filter (· != voter)
        if rest.isEmpty then .granted else .openVote rest
      else .declined
    else .openVote remaining
  | terminal, _, _ => terminal

theorem duplicate_approval (s : Ballot) (v : Nat) :
    cast (cast s v true) v true = cast s v true := by
  cases s with
  | openVote r =>
    by_cases h : v ∈ r
    · by_cases empty : (r.filter (· != v)).isEmpty = true <;> simp [cast,h,empty]
    · simp [cast,h]
  | declined | granted => rfl

theorem decline_ends (r : List Nat) (v : Nat) (h : v ∈ r) :
    cast (.openVote r) v false = .declined := by simp [cast,h]
theorem decline_sticks (events : List (Nat × Bool)) :
    events.foldl (fun s e => cast s e.1 e.2) .declined = .declined := by
  induction events with | nil => rfl | cons _ _ ih => exact ih

theorem missing_vote_waits (r : List Nat) (a b : Nat)
    (hb : b ∈ r) (hne : b ≠ a) : cast (.openVote r) a true ≠ .granted := by
  have stays : b ∈ r.filter (· != a) := by simp [hb,hne]
  have nonempty : (r.filter (· != a)).isEmpty = false :=
    List.isEmpty_eq_false_iff.mpr (List.ne_nil_of_mem stays)
  by_cases ha : a ∈ r <;> simp [cast,ha,nonempty]

def deliver (current msg : Nat) (s : Ballot) (v : Nat) (yes : Bool) :=
  if msg = current then cast s v yes else s
theorem stale_vote_ignored (a b v : Nat) (s : Ballot) (y : Bool) (h : b ≠ a) :
    deliver a b s v y = s := by simp [deliver,h]
example : cast (cast (.openVote [1,2]) 1 true) 2 true = .granted := by decide
end PartyUnanimous

namespace PartyUnanimous
inductive Event | disconnect (voter : Nat) | rejoin (voter : Nat) | vote (proposal voter : Nat) (yes : Bool)

def step (proposal : Nat) (state : Ballot) : Event → Ballot
  | .vote id voter yes => deliver proposal id state voter yes
  | .disconnect _ | .rejoin _ => state

theorem disconnect_rejoin_preserves_ballot (p voter : Nat) (s : Ballot) :
    step p (step p s (.disconnect voter)) (.rejoin voter) = s := rfl

theorem two_seat_trace (founder guest proposal : Nat) (distinct : founder ≠ guest) :
    let events := [Event.vote proposal founder true, .vote proposal founder true,
                   .disconnect guest, .rejoin guest, .vote proposal guest true]
    events.foldl (step proposal) (.openVote [founder, guest]) = .granted := by
  simp [step,deliver,cast,Ne.symm distinct]

theorem retry_after_decline (p founder guest : Nat) (different : founder ≠ guest) :
    let start := cast (.openVote [founder, guest]) founder true
    step p (step p start (.vote p guest false)) (.vote p guest true) = .declined := by
  simp [step,deliver,cast,Ne.symm different]
end PartyUnanimous

namespace PartyUnanimous
-- Until this player approves, arbitrarily many deliveries, retries and radio
-- changes either leave the player outstanding or terminate in a decline.
def outstanding (voter : Nat) : Ballot → Prop
  | .openVote r => voter ∈ r
  | .declined => True
  | .granted => False

theorem preserve_outstanding (p voter : Nat) (s : Ballot) (e : Event)
    (waiting : outstanding voter s) (other : e ≠ .vote p voter true) :
    outstanding voter (step p s e) := by
  cases e with
  | disconnect | rejoin => exact waiting
  | vote id who yes =>
    by_cases same : id = p
    · subst id
      cases s with
      | declined => simp [step,deliver,cast,outstanding]
      | granted => exact False.elim waiting
      | openVote r =>
        change voter ∈ r at waiting
        by_cases member : who ∈ r
        · cases yes with
          | false => simp [step,deliver,cast,member,outstanding]
          | true =>
            have distinct : voter ≠ who := by intro h; subst who; exact other rfl
            have remains : voter ∈ r.filter (· != who) := by simp [waiting, distinct]
            have nonempty : (r.filter (· != who)).isEmpty = false :=
              List.isEmpty_eq_false_iff.mpr (List.ne_nil_of_mem remains)
            simpa [step,deliver,cast,member,nonempty,outstanding] using remains
        · simpa [step,deliver,cast,member,outstanding] using waiting
    · simpa [step,deliver,same] using waiting

theorem missing_approval_never_grants (p voter : Nat) (es : List Event) (s : Ballot)
    (waiting : outstanding voter s) (absent : Event.vote p voter true ∉ es) :
    outstanding voter (es.foldl (step p) s) := by
  induction es generalizing s with
  | nil => exact waiting
  | cons e es ih =>
    have other : e ≠ Event.vote p voter true := by intro h; subst e; simp at absent
    have later : Event.vote p voter true ∉ es := by intro h; exact absent (List.mem_cons_of_mem _ h)
    exact ih (step p s e) (preserve_outstanding p voter s e waiting other) later
end PartyUnanimous

namespace PartyUnanimous
-- Seat 0 is the founder. Every missing player in an arbitrary seven-seat
-- trace prevents the eighth seat (the DM candidate) from being granted.
theorem seven_players_require_every_approval (p v : Nat) (seat : v < 7)
    (events : List Event) (missing : Event.vote p v true ∉ events) :
    events.foldl (step p) (.openVote (List.range 7)) ≠ .granted := by
  have waiting : outstanding v (.openVote (List.range 7)) := List.mem_range.mpr seat
  have safe := missing_approval_never_grants p v events _ waiting missing
  intro grant
  rw [grant] at safe
  exact safe

-- Replay the measured ordering, including a duplicate, an absent player
-- returning, and the final vote that actually grants admission.
example :
    ([Event.vote 1 0 true, .disconnect 1, .vote 1 2 true, .vote 1 2 true,
      .vote 1 3 true, .vote 1 4 true, .vote 1 5 true, .vote 1 6 true,
      .rejoin 1].foldl (step 1) (.openVote (List.range 7))) = .openVote [1] := by decide
example : step 1 (.openVote [1]) (.vote 1 1 true) = .granted := by decide
end PartyUnanimous
