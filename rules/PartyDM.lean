-- A single durable response cell, addressed to a party/session/request/player.
namespace PartyDM

structure Address where
  party : Nat
  session : Nat
  request : Nat
  player : Nat
  character : Nat
  deriving DecidableEq, Repr

inductive Kind where
  | check (ability : Nat) (skill : Option Nat)
  | save (ability : Nat)
  | initiative
  deriving DecidableEq, Repr

structure Sources where
  advantage : Bool
  disadvantage : Bool
  deriving DecidableEq, Repr

def diceMode (dm sheet : Sources) : Int :=
  (if dm.advantage || sheet.advantage then 1 else 0) -
  (if dm.disadvantage || sheet.disadvantage then 1 else 0)

theorem opposing_cancel (dm sheet : Sources)
    (a : (dm.advantage || sheet.advantage) = true)
    (d : (dm.disadvantage || sheet.disadvantage) = true) :
    diceMode dm sheet = 0 := by simp [diceMode, a, d]

structure Prompt where
  key : Address
  kind : Kind
  sources : Sources
  deriving DecidableEq, Repr

structure Secret where
  dc : Option Int
  adjustment : Int
  overridePass : Option Bool

structure Call where
  prompt : Prompt
  secret : Secret

-- dm is the confirmed DM for this party/session, peer is authenticated by the transport.
def deliver (dm peer : Nat) (active : Address) (call : Call) : Option Prompt :=
  if dm = peer ∧ active = call.prompt.key then some call.prompt else none

theorem secret_independent (dm peer : Nat) (active : Address) (p : Prompt) (a b : Secret) :
    deliver dm peer active ⟨p,a⟩ = deliver dm peer active ⟨p,b⟩ := rfl

theorem delivered_iff (dm peer : Nat) (active : Address) (c : Call) :
    deliver dm peer active c = some c.prompt ↔ dm = peer ∧ active = c.prompt.key := by
  by_cases h : dm = peer ∧ active = c.prompt.key <;> simp [deliver, h]

inductive Reply where
  | rolled (sheetTotal : Int)
  | declined
  deriving DecidableEq, Repr

-- Read/commit one journal cell atomically. A close rejects late submissions.
def record (openCall : Bool) (expected received : Address) (peer : Nat)
    (old : Option Reply) (r : Reply) : Option Reply :=
  if openCall && decide (expected = received ∧ peer = expected.player)
  then old.orElse (fun _ => some r) else old

theorem first_reply (k : Address) (r : Reply) :
    record true k k k.player none r = some r := by simp [record, Option.orElse]

theorem terminal_stays (o : Bool) (k msg : Address) (p : Nat) (first later : Reply) :
    record o k msg p (some first) later = some first := by
  unfold record; split <;> rfl

theorem stale_or_wrong (o : Bool) (k msg : Address) (p : Nat) (old : Option Reply)
    (r : Reply) (h : ¬ (k = msg ∧ p = k.player)) :
    record o k msg p old r = old := by simp [record, h]

theorem closed_stays (k msg : Address) (p : Nat) (old : Option Reply) (r : Reply) :
    record false k msg p old r = old := rfl

def ruling (s : Secret) (total : Int) : Option Bool :=
  s.overridePass.orElse fun _ => s.dc.map fun dc => decide (dc ≤ total + s.adjustment)

theorem override_wins (dc : Option Int) (mod total : Int) (v : Bool) :
    ruling ⟨dc,mod,some v⟩ total = some v := rfl

theorem meets_dc (dc mod total : Int) :
    ruling ⟨some dc,mod,none⟩ total = some true ↔ dc ≤ total + mod := by simp [ruling, Option.orElse]

-- Worked table examples: same player's 13, three private rulings.
example : ruling ⟨some 15, 2, none⟩ 13 = some true := rfl
example : ruling ⟨some 15, 0, none⟩ 13 = some false := rfl
example : ruling ⟨none, 0, none⟩ 13 = none := rfl

-- Monitoring is live and explicitly enabled for a session. The sender identity
-- comes from the authenticated connection, not from a self-reported event.
structure Session where
  party : Nat
  epoch : Nat
  dm : Nat
  deriving DecidableEq

def observable (active origin : Session) (recipient sender : Nat)
    (members : List Nat) (sharing present : Bool) : Prop :=
  active = origin ∧ recipient = active.dm ∧ sender ∈ members ∧ sharing = true ∧ present = true

theorem monitor_scope {a o : Session} {r p : Nat} {m : List Nat} {s online : Bool}
    (h : observable a o r p m s online) :
    a = o ∧ r = a.dm ∧ p ∈ m ∧ s = true ∧ online = true := h

-- Ties remain unresolved for table adjudication. No hidden check DC is involved.
def before (left right : Int) : Option Bool :=
  if left = right then none else some (decide (left > right))

theorem tied_waits (n : Int) : before n n = none := by simp [before]

-- Evaluate the 2014 group check only after every participant has a ruling.
def groupResult (participants passed resolved : Nat) : Option Bool :=
  if participants = 0 ∨ resolved ≠ participants ∨ passed > resolved then none
  else some (decide (2 * passed ≥ participants))

example : groupResult 4 2 4 = some true := rfl
example : groupResult 3 1 3 = some false := rfl
example : groupResult 4 2 3 = none := rfl

structure Combatant where
  id : Nat
  initiative : Int
  revealed : Bool
  deriving Repr, DecidableEq

def higher (a b : Combatant) := decide (a.initiative ≥ b.initiative)
def dmOrder (xs : List Combatant) := xs.mergeSort higher

theorem order_preserves_entries (xs : List Combatant) : (dmOrder xs).Perm xs :=
  List.mergeSort_perm xs higher

theorem highest_first (xs : List Combatant) : (dmOrder xs).Pairwise (fun a b => higher a b = true) := by
  apply List.sorted_mergeSort
  · intro a b c; simp [higher]; omega
  · intro a b; simp [higher]; omega

def publicOrder (xs : List Combatant) := (dmOrder xs).filter Combatant.revealed
theorem public_only_revealed (xs : List Combatant) (p : Combatant) (h : p ∈ publicOrder xs) :
    p.revealed = true := (List.mem_filter.mp h).2

end PartyDM
