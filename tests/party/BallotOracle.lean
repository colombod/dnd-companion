import PartyConsensus

def main : IO Unit := do
  for seats in [2:9] do
    let roster := List.range seats
    for target in roster do
      for proposer in roster do
        if proposer != target then
          for mask in [0:2^seats] do
            let vote := fun voter => voter == proposer || mask.testBit voter
            let outcome := PartyConsensus.removal 42 42 target roster vote
            IO.println s!"{seats} {target} {proposer} {mask} {if outcome then 1 else 0}"
