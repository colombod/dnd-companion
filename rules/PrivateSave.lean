-- A request key names one campaign, DM and monotonically numbered save.
-- Storage commits are atomic. Delivery can be delayed or repeated.
structure PublicRoll where
  face : Fin 20
  bonus : Int
deriving DecidableEq

namespace PrivateSave
def receive (saved : Option PublicRoll) (reply : PublicRoll) : Option PublicRoll :=
  some (saved.getD reply)

theorem replay_counts_once (s : Option PublicRoll) (first retry : PublicRoll) :
    receive (receive s first) retry = receive s first := by cases s <;> rfl

def publicReply (r : PublicRoll) (_dmAdjustment _dc : Int) := r

theorem private_ruling_has_same_wire_value (r : PublicRoll) (a b c d : Int) :
    publicReply r a b = publicReply r c d := rfl
end PrivateSave

namespace PrivateSave
inductive Phase | pending | rolled (r : PublicRoll) | acknowledged (r : PublicRoll)
deriving DecidableEq
inductive Event | roll (r : PublicRoll) | fetch | drop | rejoin | ack

def step : Phase → Event → Phase
  | .pending, .roll r => .rolled r
  | .rolled r, .ack => .acknowledged r
  | s, _ => s

def value : Phase → Option PublicRoll
  | .pending => none
  | .rolled r | .acknowledged r => some r

theorem no_ack_before_roll : step .pending .ack = .pending := rfl

theorem keep_roll (s : Phase) (r : PublicRoll) (h : value s = some r) (e : Event) :
    value (step s e) = some r := by cases s <;> cases e <;> simp_all [value,step]

theorem any_reconnect_trace (es : List Event) (s : Phase) (r : PublicRoll)
    (h : value s = some r) : value (es.foldl step s) = some r := by
  induction es generalizing s with
  | nil => exact h
  | cons e es ih => exact ih (step s e) (keep_roll s r h e)
end PrivateSave
