namespace PartyPortraitBudget

-- Storage payload only; excludes allocator, stack, BLE and hash contexts.
theorem staging_budget (active : Nat) (h : active ≤ 3) :
    active * 512 + 128 ≤ 1664 := by omega

def nextOffset (cursor offset count : Nat) (sameRevision : Bool) :=
  if sameRevision && decide (offset = cursor ∧ 0 < count ∧ count ≤ 128 ∧ cursor + count ≤ 4608)
  then cursor + count else cursor

theorem bounded_step (cursor offset count : Nat) (same : Bool) (h : cursor ≤ 4608) :
    cursor ≤ nextOffset cursor offset count same ∧
    nextOffset cursor offset count same ≤ min 4608 (cursor + 128) := by
  unfold nextOffset
  split <;> simp_all <;> omega

theorem wrong_offset (cursor offset count : Nat) (same : Bool) (h : offset ≠ cursor) :
    nextOffset cursor offset count same = cursor := by simp [nextOffset, h]

end PartyPortraitBudget
