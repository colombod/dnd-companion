import Std

namespace PartyTransfer

-- One uniquely keyed transfer of one item. Each event updates at most one
-- endpoint's durable record. Lost messages and ordinary reboots leave it alone.
inductive Sender | available | reserved | sent | returned deriving DecidableEq, Repr
inductive Receiver | pending | accepted | declined deriving DecidableEq, Repr
structure Ledger where
  sender : Sender
  receiver : Receiver
  deriving DecidableEq, Repr
inductive Event | offer | accept | decline | ackAccept | ackDecline | rebootSender
  | rebootReceiver | drop deriving DecidableEq

def step (s : Ledger) (e : Event) : Ledger :=
  match e, s.sender, s.receiver with
  | .offer, .available, _ => { s with sender := .reserved }
  | .accept, .reserved, .pending => { s with receiver := .accepted }
  | .decline, .reserved, .pending => { s with receiver := .declined }
  | .ackAccept, .reserved, .accepted => { s with sender := .sent }
  | .ackDecline, .reserved, .declined => { s with sender := .returned }
  | _, _, _ => s

def initial : Ledger := ⟨.available, .pending⟩

-- The reservation represents value in transit until the receiver takes ownership.
-- Once accepted, the unacknowledged reservation is only a delivery record.
def availableToSender (s : Ledger) : Nat :=
  if s.sender == .available || s.sender == .returned then 1 else 0
def ownedByReceiver (s : Ledger) : Nat := if s.receiver == .accepted then 1 else 0
def inTransit (s : Ledger) : Nat :=
  if s.sender == .reserved && s.receiver != .accepted then 1 else 0

def Valid (s : Ledger) : Prop :=
  match s.sender with
  | .available => s.receiver = .pending
  | .reserved => True
  | .sent => s.receiver = .accepted
  | .returned => s.receiver = .declined

theorem step_valid (s : Ledger) (e : Event) (h : Valid s) : Valid (step s e) := by
  obtain ⟨a,b⟩ := s
  cases a <;> cases b <;> cases e <;> simp_all [Valid, step]

theorem trace_valid (s : Ledger) (es : List Event) (h : Valid s) :
    Valid (es.foldl step s) := by
  induction es generalizing s with
  | nil => exact h
  | cons e es ih => exact ih _ (step_valid s e h)

theorem conservation (es : List Event) :
    let s := es.foldl step initial
    availableToSender s + ownedByReceiver s + inTransit s = 1 := by
  have h := trace_valid initial es (by decide : initial.receiver = .pending)
  generalize es.foldl step initial = s at *
  obtain ⟨a,b⟩ := s
  cases a <;> cases b <;> simp_all [Valid, availableToSender, ownedByReceiver, inTransit]

theorem accepted_ack_after_reboots :
    [Event.rebootSender, .rebootReceiver, .accept, .ackAccept, .ackAccept].foldl step
      ⟨.reserved, .accepted⟩ = ⟨.sent, .accepted⟩ := by decide

end PartyTransfer
