import Std

namespace Combat

inductive Hit where | miss | hit | critical deriving DecidableEq
def permitted (face : Nat) (h : Hit) : Bool :=
  if face == 1 then h == .miss else if face == 20 then h != .miss else face <= 20
theorem natural_one_misses (h : Hit) : permitted 1 h = (h == .miss) := rfl
theorem natural_twenty_hits : permitted 20 .miss = false := rfl
def dice (h : Hit) (n : Nat) := match h with
  | .miss => 0 | .hit => n | .critical => 2*n

theorem critical_doubles_dice (n : Nat) : dice .critical n = n+n := by simp [dice, Nat.two_mul]
def damage (h : Hit) (faces : List Int) (flat : Int) : Int :=
  if h == .miss then 0 else max 0 (faces.sum + flat)
theorem critical_flat_once (xs : List Int) (flat : Int) :
    damage .critical xs flat = max 0 (xs.sum + flat) := rfl

-- An Attack action grants a budget. Spending remaining swings never buys a second action.
def swing (paid : Bool) (left capacity : Nat) : Option (Bool × Nat) :=
  match left with
  | n+1 => some (paid,n)
  | 0 => if paid then none else some (true,capacity-1)
theorem extra_attack_already_paid (n capacity : Nat) :
    swing true (n+1) capacity = some (true,n) := rfl
theorem exhausted_action (capacity : Nat) : swing true 0 capacity = none := rfl

-- Payment codes: 0 ordinary hit, 1 free casting, 2 first-level slot.
structure Account where
  action : Bool := false
  bonus : Bool := false
  free : Bool := true
  slots : Nat := 1
  swings : Nat := 0
  rev : Nat := 0
  deriving Repr, DecidableEq

def smite (modern : Bool) (h : Hit) (payment : Nat) (s : Account) : Option Account :=
  if payment == 0 then some s
  else if h == .miss || (modern && s.bonus) then none
  else if payment == 1 then
    if modern && s.free then some {s with bonus := true, free := false} else none
  else if s.slots == 0 then none
  else some {s with bonus := s.bonus || modern, slots := s.slots-1}

theorem missed_smite (m : Bool) (p : Nat) (s : Account) :
    smite m .miss (p+1) s = none := by simp [smite]
theorem slot_cost (m : Bool) (s t : Account) (ok : smite m .hit 2 s = some t) :
    t.slots+1 = s.slots := by
  unfold smite at ok
  simp only [BEq.beq] at ok
  grind

structure Receipt where
  before : Account
  afterState : Account

def resolve (modern : Bool) (h : Hit) (payment expected : Nat) (s : Account) : Option Receipt :=
  if expected != s.rev then none
  else match swing s.action s.swings 2 with
  | none => none
  | some (paid,left) =>
    match smite modern h payment {s with action := paid, swings := left} with
    | none => none
    | some next => some ⟨s,{next with rev := s.rev+1}⟩

theorem stale_rejected (m : Bool) (h : Hit) (p r : Nat) (s : Account) (ne : r ≠ s.rev) :
    resolve m h p r s = none := by simp [resolve,ne]
def undo (r : Receipt) := r.before
theorem undo_exact (m : Bool) (h : Hit) (p n : Nat) (s : Account) (r : Receipt)
    (ok : resolve m h p n s = some r) : undo r = s := by
  unfold resolve at ok
  split at ok <;> try contradiction
  split at ok <;> try contradiction
  split at ok <;> try contradiction
  cases ok
  rfl

def flurry (modern attacked bonus : Bool) (level points remaining : Nat) : Option (Nat × Nat) :=
  if level < 2 || (!modern && !attacked) then none
  else if remaining > 0 then some (points, remaining-1)
  else if bonus || points == 0 then none
  else some (points-1, if modern && level >= 10 then 2 else 1)

def run : IO Unit := do
  for modern in [false,true] do
    for h in [Hit.miss,.hit,.critical] do
      for payment in [:3] do
        for action in [false,true] do
          for bonus in [false,true] do
            for free in [false,true] do
              for slots in [:3] do
                for left in [:2] do
                  let s : Account := { action, bonus, free, slots, swings := left }
                  match resolve modern h payment 0 s with
                  | none => IO.println "reject"
                  | some r =>
                    let t := r.afterState
                    IO.println s!"{t.action.toNat} {t.bonus.toNat} {t.free.toNat} {t.slots} {t.swings} {t.rev} {dice h 1}"
    for level in [1,2,5,10,20] do
      for attacked in [false,true] do
        for bonus in [false,true] do
          for points in [0,1,2] do
            for remaining in [:3] do
              match flurry modern attacked bonus level points remaining with
              | some (p,r) => IO.println s!"{p} {r}"
              | none => IO.println "reject"
  for h in [Hit.miss,.hit,.critical] do
    for count in [1,2] do
      for flat in [(-6 : Int),0,4] do
        let faces := List.replicate (dice h count) (3 : Int)
        IO.println s!"{damage h faces flat} {faces.length}"
  for face in [1:21] do
    for h in [Hit.miss,.hit,.critical] do IO.println (permitted face h).toNat
end Combat

def main := Combat.run
