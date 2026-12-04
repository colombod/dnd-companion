namespace PartyDMRole

-- A grant names one party, an authenticated board, and a host-issued generation.
structure Grant where
  party : Nat
  board : Nat
  generation : Nat
  deriving DecidableEq

inductive Local where
  | character
  | waiting (request : Nat)
  | desk (grant : Grant)
  | releasing (grant : Grant)
  deriving DecidableEq

def receiveApproval (s : Local) (request : Nat) (g : Grant) : Local :=
  if s = .waiting request then .desk g else s

def allowed (s : Local) (host : Option Grant) (authenticated : Bool) (g : Grant) : Bool :=
  authenticated && decide (s = .desk g ∧ host = some g)

def release (host : Option Grant) (departing : Grant) : Option Grant :=
  if host = some departing then none else host

theorem at_most_one (s t : Local) (h : Option Grant) (a b : Grant)
    (x : allowed s h true a = true) (y : allowed t h true b = true) : a = b := by
  simp [allowed] at x y
  exact Option.some.inj (x.2.symm.trans y.2)

theorem offline_blocks (s : Local) (h : Option Grant) (g : Grant) :
    allowed s h false g = false := rfl

theorem release_pending_blocks (h : Option Grant) (online : Bool) (a b : Grant) :
    allowed (.releasing a) h online b = false := by simp [allowed]

theorem older_release_safe (old current : Grant) (hne : current ≠ old) :
    release (some current) old = some current := by simp [release, hne]

theorem cancelled_ignores_grant (request : Nat) (g : Grant) :
    receiveApproval .character request g = .character := rfl
-- The caller supplies the authenticated vote lookup for exactly this proposal
-- (party, candidate, request and roster generation). Missing votes map to none.
def admit (epoch snapshot : Nat) (electors : List Nat) (vote : Nat → Option Bool) : Bool :=
  decide (epoch = snapshot) && !electors.isEmpty && electors.all (fun p => vote p == some true)

theorem every_member_approved {epoch snapshot p : Nat} {members : List Nat}
    {votes : Nat → Option Bool} (h : admit epoch snapshot members votes = true)
    (member : p ∈ members) : votes p = some true := by
  simp [admit] at h
  exact h.2 p member

theorem stale_roster_blocks (a b : Nat) (h : a ≠ b) (ms : List Nat) (v : Nat → Option Bool) :
    admit a b ms v = false := by simp [admit, h]
-- Admission to one party, indexed by board. Only confirmed leave clears a binding.
inductive Identity where
  | player (profile : Nat)
  | dm (profile : Nat)
  deriving DecidableEq

def joinAs (bound : Option Identity) (chosen : Identity) : Option Identity :=
  bound.orElse (fun _ => some chosen)

theorem joined_identity_locked (original chosen : Identity) :
    joinAs (some original) chosen = some original := rfl

theorem repeated_requests_preserve_identity (original : Identity) (requests : List Identity) :
    requests.foldl joinAs (some original) = some original := by
  induction requests with
  | nil => rfl
  | cons head tail ih => exact ih

end PartyDMRole
