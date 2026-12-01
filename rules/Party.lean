import Std

namespace Party

-- A peer is a bonded board ID. A distinct party is selected by its saved ID.
structure Dial where
  roster : List (Nat × Nat)
  selected : Nat
  enabled : Bool
  online : List Nat
  deriving DecidableEq, Repr

def pair (d : Dial) (peer : Nat) (bond code mine theirs : Bool) : Dial :=
  if bond && code && mine && theirs then
    {d with roster := ((d.selected,peer) :: d.roster).eraseDups, online := if peer ∈ d.online then d.online else peer :: d.online}
  else d

def reboot (d : Dial) : Dial := {d with online := []}

def recall (d : Dial) (party peer : Nat) (authenticated : Bool) : Dial :=
  if d.enabled && authenticated && party == d.selected && d.roster.contains (party,peer)
  then {d with online := if peer ∈ d.online then d.online else peer :: d.online} else d

example (d : Dial) (p : Nat) (b c m : Bool) : pair d p b c m false = d := by simp [pair]
example (d : Dial) : (reboot d).roster = d.roster ∧ (reboot d).selected = d.selected := by simp [reboot]
example (d : Dial) (p q : Nat) : recall (reboot d) p q false = reboot d := by simp [recall]
example (d : Dial) (q : Nat) (on : d.enabled = true) (member : (d.selected,q) ∈ d.roster) :
    (recall (reboot d) d.selected q true).online = [q] := by simp [recall,reboot,on,member]

theorem pairing_requires_consent (d : Dial) (p : Nat) (b c m t : Bool)
    (changed : pair d p b c m t ≠ d) : b = true ∧ c = true ∧ m = true ∧ t = true := by
  cases b <;> cases c <;> cases m <;> cases t <;> simp_all [pair]

theorem wrong_party (d : Dial) (party peer : Nat) (auth : Bool) (h : party ≠ d.selected) :
    recall (reboot d) party peer auth = reboot d := by simp [recall,reboot,h]

theorem rejoin_preserves_other_members (d : Dial) (peer other : Nat)
    (present : other ∈ d.online) :
    other ∈ (recall d d.selected peer true).online := by
  unfold recall
  split
  · split <;> simp_all
  · exact present

-- One legal slot pool at the selected level; legality includes the ordinary
-- casting-engine checks. Outbox and resource change form one durable commit.
structure Cast where
  slots : Nat
  history : List Nat
  concentration : Option Nat
  outbox : List (Nat × Nat)
  deriving DecidableEq, Repr

def commit (s : Cast) (id level manual : Nat) (targets : List Nat) (legal : Bool) : Cast :=
  if legal && level > 0 && s.slots > 0 && !s.history.contains id &&
      targets.Nodup && manual + targets.length ≤ level + 2 then
    ⟨s.slots-1, id::s.history, some id, targets.map (id, ·) ++ s.outbox⟩
  else s

theorem replay (s : Cast) (id level manual : Nat) (ts : List Nat) (ok : Bool) :
    let next := commit s id level manual ts ok
    commit next id level manual ts ok = next := by
  dsimp only
  unfold commit
  split <;> rename_i h
  · simp
  · simp

example (s : Cast) (id level manual : Nat) (ts : List Nat) (ok : Bool)
    (h : level + 2 < manual + ts.length) : commit s id level manual ts ok = s := by
  simp [commit, Nat.not_le.mpr h]

theorem changed_cast (s : Cast) (id level manual : Nat) (ts : List Nat) (ok : Bool)
    (h : commit s id level manual ts ok ≠ s) :
    (commit s id level manual ts ok).slots = s.slots - 1 ∧
    (commit s id level manual ts ok).concentration = some id := by
  unfold commit at *
  split at h <;> simp_all

-- A committed cast appends one addressed offer per selected identity.
theorem selected_outbox (s : Cast) (id level manual : Nat) (targets : List Nat)
    (legal : Bool) (changed : commit s id level manual targets legal ≠ s) :
    (commit s id level manual targets legal).outbox =
      targets.map (id, ·) ++ s.outbox ∧ targets.Nodup := by
  unfold commit at *
  split at changed <;> simp_all

theorem offer_iff_selected (id peer : Nat) (targets : List Nat) :
    (id,peer) ∈ targets.map (id, ·) ↔ peer ∈ targets := by simp

-- One receiver journal entry per (party, caster, cast, target board, character).
inductive Receipt | unseen | accepted | declined | ended deriving DecidableEq, Repr
def receive (r : Receipt) (verified live sameCharacter accept : Bool) : Receipt :=
  if verified && live && sameCharacter && r == .unseen then
    if accept then .accepted else .declined
  else r

theorem duplicate (r : Receipt) (v l c a : Bool) :
    receive (receive r v l c a) v l c a = receive r v l c a := by
  cases r <;> cases v <;> cases l <;> cases c <;> cases a <;> decide

example (r : Receipt) (v l a : Bool) : receive r v l false a = r := by simp [receive]
example (v l c a : Bool) : receive .ended v l c a = .ended := by simp [receive]
example : (commit ⟨2,[],none,[]⟩ 17 1 3 [] true) = ⟨1,[17],some 17,[]⟩ := by decide
example : (commit ⟨2,[],none,[]⟩ 17 2 2 [7,8] true).outbox = [(17,7),(17,8)] := by decide
-- One entry per cast at each receiver. The transport supplies the verified
-- envelope and sender identity. A wrongly delivered envelope cannot prompt.
def addressedReceive (r : Receipt) (envelopeTarget localPeer : Nat)
    (verified live sameCharacter accept : Bool) : Receipt :=
  if envelopeTarget = localPeer then receive r verified live sameCharacter accept else r

theorem unselected_unchanged (id peer : Nat) (targets : List Nat) (toPeer : Nat)
    (issued : (id,toPeer) ∈ targets.map (id, ·)) (absent : peer ∉ targets)
    (r : Receipt) (v l c a : Bool) :
    addressedReceive r toPeer peer v l c a = r := by
  have different : toPeer ≠ peer := by
    intro eq
    subst toPeer
    exact absent ((offer_iff_selected id peer targets).mp issued)
  simp [addressedReceive, different]

example (peer : Nat) : addressedReceive .unseen peer peer true true true true = .accepted := by
  simp [addressedReceive, receive]

-- Each board owns its own sheet. The coordinator can also be a target.
def castAt (sheets : Nat → Cast) (actor id level manual : Nat)
    (targets : List Nat) (legal : Bool) (board : Nat) : Cast :=
  if board = actor then commit (sheets actor) id level manual targets legal else sheets board

theorem only_actor_changes (sheets : Nat → Cast) (actor board id level manual : Nat)
    (ts : List Nat) (legal : Bool) (other : board ≠ actor) :
    castAt sheets actor id level manual ts legal board = sheets board := by
  simp [castAt, other]

structure Envelope where
  party : Nat
  actor : Nat
  castId : Nat
  target : Nat
  deriving DecidableEq

def relay (activeParty verifiedSender : Nat) (members : List Nat) (e : Envelope) :
    Option Envelope :=
  if e.party = activeParty ∧ e.actor = verifiedSender ∧
     e.actor ∈ members ∧ e.target ∈ members then some e else none

theorem forwarded_unchanged (p sender : Nat) (members : List Nat) (input output : Envelope)
    (ok : relay p sender members input = some output) :
    input = output ∧ input.actor = sender ∧ input.party = p := by
  unfold relay at ok
  split at ok <;> simp_all

end Party
