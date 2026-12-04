-- Safety specification for a table of up to eight devices. One roster snapshot
-- has one entry per admitted board. A ballot cell is one durable vote for the
-- given campaign, roster revision and term. Connectivity never changes it.
namespace PartyConsensus

abbrev Ballots := List (Option Nat)
def votes (candidate : Nat) : Ballots → Nat
  | [] => 0
  | seat :: rest => (if seat = some candidate then 1 else 0) + votes candidate rest

def majority (candidate : Nat) (cells : Ballots) : Prop :=
  cells.length < 2 * votes candidate cells

theorem disjoint_votes (a b : Nat) (different : a ≠ b) (cells : Ballots) :
    votes a cells + votes b cells ≤ cells.length := by
  induction cells with
  | nil => simp [votes]
  | cons seat rest ih =>
    by_cases ha : seat = some a
    · have hb : seat ≠ some b := by intro h; exact different (Option.some.inj (ha.symm.trans h))
      simp [votes, ha, different] at *; omega
    · by_cases hb : seat = some b <;> simp [votes, ha, hb, Ne.symm different] at * <;> omega

theorem one_leader_per_snapshot (a b : Nat) (cells : Ballots)
    (ha : majority a cells) (hb : majority b cells) : a = b := by
  by_cases h : a = b
  · exact h
  · have bound := disjoint_votes a b h cells
    unfold majority at ha hb
    omega

theorem partition_of_four_cannot_elect (a : Nat) (cells : Ballots)
    (size : cells.length = 8) (present : votes a cells ≤ 4) : ¬ majority a cells := by
  unfold majority; omega

structure Epoch where
  campaign : Nat
  revision : Nat
  term : Nat
  leader : Nat
  deriving DecidableEq
structure State where
  epoch : Epoch
  checkpoint : Nat
  turn : Nat
  deriving DecidableEq

-- A successor needs a quorum and the exact committed checkpoint. Advance one
-- term while carrying encounter state; unrelated and stale commands are fenced.
def handover (s : State) (candidate checkpoint : Nat) (cells : Ballots) : Option State :=
  if cells.length < 2 * votes candidate cells && checkpoint == s.checkpoint then
    some {s with epoch := {s.epoch with term := s.epoch.term + 1, leader := candidate}}
  else none

theorem successful_handover (s t : State) (c checkpoint : Nat) (cells : Ballots)
    (h : handover s c checkpoint cells = some t) :
    majority c cells ∧ checkpoint = s.checkpoint ∧ t.turn = s.turn ∧
    t.epoch.term = s.epoch.term + 1 ∧ t.epoch.revision = s.epoch.revision := by
  unfold handover at h
  split at h
  next guard =>
    simp at guard
    cases h
    exact ⟨guard.1, guard.2, rfl, rfl, rfl⟩
  next => contradiction

def canCommit (s : State) (sender : Epoch) (op : Nat) : Bool :=
  sender == s.epoch && op == s.checkpoint + 1

theorem stale_epoch_rejected (s : State) (e : Epoch) (op : Nat) (stale : e ≠ s.epoch) :
    canCommit s e op = false := by simp [canCommit, stale]
theorem committed_id_rejected (s : State) (op : Nat) (old : op ≤ s.checkpoint) :
    canCommit s s.epoch op = false := by
  have h : op ≠ s.checkpoint + 1 := by omega
  simp [canCommit,h]

-- At the commit boundary a successor retains the turn and checkpoint. The
-- displaced host cannot append, and a replay of the last commit cannot append
-- even when resubmitted under the successor's term.
theorem midturn_rejoin (s t : State) (candidate checkpoint : Nat) (cells : Ballots)
    (h : handover s candidate checkpoint cells = some t) :
    t.turn = s.turn ∧ t.checkpoint = s.checkpoint ∧
    canCommit t s.epoch (s.checkpoint + 1) = false ∧
    canCommit t t.epoch s.checkpoint = false := by
  unfold handover at h
  split at h
  · cases h
    simp [canCommit]
    intro eq
    have impossible := congrArg Epoch.term eq
    simp at impossible
  · contradiction

-- Each voter can write once to a snapshot cell; a crash/rejoin restores it.
def castVote (old : Option Nat) (candidate : Nat) : Option Nat :=
  some (old.getD candidate)
theorem voter_cannot_double_vote (old : Option Nat) (a b : Nat) :
    castVote (castVote old a) b = castVote old a := by cases old <;> rfl

structure Proposal where
  base : Epoch
  candidate : Nat
  checkpoint : Nat

-- The caller supplies the committed roster and authenticated per-board cells.
-- Offline members retain their places in the denominator. Vote storage is
-- scoped to the base epoch and successor term across all network partitions.
def elect (s : State) (p : Proposal) (roster : List Nat) (cell : Nat → Option Nat) :=
  if p.base = s.epoch ∧ p.candidate ∈ roster ∧ roster.Nodup ∧ roster.length ≤ 8 then
    handover s p.candidate p.checkpoint (roster.map cell)
  else none

theorem elected_member_current_snapshot (s t : State) (p : Proposal) (r : List Nat)
    (v : Nat → Option Nat) (h : elect s p r v = some t) :
    p.base = s.epoch ∧ p.candidate ∈ r ∧ r.Nodup ∧ r.length ≤ 8 := by
  unfold elect at h; split at h
  next valid => exact valid
  next => contradiction

theorem elections_agree (s x y : State) (a b : Proposal) (r : List Nat)
    (v : Nat → Option Nat) (hx : elect s a r v = some x) (hy : elect s b r v = some y) :
    a.candidate = b.candidate := by
  have ax := elected_member_current_snapshot _ _ _ _ _ hx
  have by' := elected_member_current_snapshot _ _ _ _ _ hy
  simp [elect, ax, by'] at hx hy
  exact one_leader_per_snapshot _ _ _ (successful_handover _ _ _ _ _ hx).1
    (successful_handover _ _ _ _ _ hy).1

-- Lanterns has seven players and Mira. Orphen is seat 0, Ember is seat 1.
-- Dropping the founder's radio does not shrink the roster. Four live votes
-- leave the turn paused; the fifth elects Ember at the same checkpoint.
private def lanterns : State := ⟨⟨17, 8, 1, 0⟩, 23, 4⟩
private def ember : Proposal := ⟨lanterns.epoch, 1, 23⟩
private def supporters (n voter : Nat) : Option Nat :=
  if 1 ≤ voter ∧ voter ≤ n then some 1 else none

example : elect lanterns ember (List.range 8) (supporters 4) = none := by decide
example : elect lanterns {ember with checkpoint := 22} (List.range 8) (supporters 5)
    = none := by decide
example : elect lanterns ember (List.range 8) (supporters 5)
    = some ⟨⟨17, 8, 2, 1⟩, 23, 4⟩ := by decide

-- Removal uses the other seats' majority, unlike leader election.
def removalPassed (otherSeats approvals : Nat) := otherSeats < 2 * approvals
example : removalPassed 1 1 := by unfold removalPassed; decide
example : ¬ removalPassed 2 1 := by unfold removalPassed; decide
end PartyConsensus

namespace PartyConsensus
-- The initiating member is one approval. Only other roster members may vote;
-- the authenticated voter cell prevents a repeat from contributing twice.
def removal (current proposal target : Nat) (roster : List Nat) (yes : Nat → Bool) : Bool :=
  let others := roster.filter (· != target)
  current == proposal && roster.Nodup && roster.contains target && others.length > 0 &&
    others.length < 2 * (others.filter yes).length

theorem stale_removal (current proposal target : Nat) (r : List Nat) (yes : Nat → Bool)
    (h : current ≠ proposal) : removal current proposal target r yes = false := by
  simp [removal,h]
theorem two_seat_removal (a b rev : Nat) (h : a ≠ b) :
    removal rev rev b [a,b] (· == a) = true := by simp [removal,h]
end PartyConsensus

namespace PartyConsensus
-- One verified endorsement per eligible seat. On the radio these cells are
-- bound to the full checkpoint by HMAC, including the successor and turn.
def certificateCells (candidate : Nat) (valid : List Bool) : Ballots :=
  valid.map (fun ok => if ok then some candidate else none)

theorem certificate_votes (candidate : Nat) (valid : List Bool) :
    votes candidate (certificateCells candidate valid) = valid.count true := by
  induction valid with
  | nil => rfl
  | cons ok rest ih =>
    cases ok <;> simp [certificateCells, votes] at * <;> omega

-- The displaced founder remains in the eight-seat denominator even when
-- offline. Replaying a seat's token leaves its one boolean cell unchanged.
theorem full_table_certificate (candidate : Nat) (valid : List Bool) (size : valid.length = 7) :
    majority candidate (none :: certificateCells candidate valid) ↔ 5 ≤ valid.count true := by
  unfold majority
  have len : (certificateCells candidate valid).length = 7 := by simp [certificateCells, size]
  simp [votes, len, certificate_votes]
  omega
end PartyConsensus

namespace PartyConsensus
-- The initiative cursor and the result of a previously opened action are
-- separate durable records. Missing information remains pending during election.
structure PendingTurn where
  turn : Nat
  action : Nat
  result : Option Nat
  deriving DecidableEq

def advancePending (s : PendingTurn) : PendingTurn := {s with turn := s.turn + 1}

def reconcileLate (s : PendingTurn) (action face : Nat) : Option PendingTurn :=
  if action ≠ s.action ∨ face < 1 ∨ face > 20 then none
  else if s.result = none ∨ s.result = some face then some {s with result := some face}
  else none

theorem pending_survives_advance (s : PendingTurn) :
    (advancePending s).result = s.result := rfl

theorem late_roll_preserves_turn (s t : PendingTurn) (a f : Nat)
    (h : reconcileLate s a f = some t) :
    t.turn = s.turn ∧ t.action = s.action ∧ reconcileLate t a f = some t := by
  unfold reconcileLate at h
  split at h
  · contradiction
  · rename_i valid
    split at h
    · cases h
      simp [reconcileLate]; omega
    · contradiction
end PartyConsensus
