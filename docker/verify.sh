set -eu
for proof in rules/*.lean; do lean "$proof"; done
c++ -std=c++17 -Wall -Wextra tools/check_rules.cpp -o /tmp/check_rules
/tmp/check_rules > /tmp/cpp-rolls.txt
lean --run rules/Dice.lean > /tmp/lean-rolls.txt
cmp /tmp/cpp-rolls.txt /tmp/lean-rolls.txt
echo "C++ dice results match the Lean model."
c++ -std=c++17 -Itools/test_support tools/check_session.cpp firmware/Companion/session_store.cpp -o /tmp/check_session
/tmp/check_session
for suite in tools/check_party_*.py; do python3 "$suite"; done
python3 tools/check_device_art.py
