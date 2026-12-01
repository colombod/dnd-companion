"""Executable interaction sketch. Editing a label never changes its party ID."""
from dataclasses import dataclass, replace
from string import ascii_lowercase, ascii_uppercase, digits

SETS = (ascii_lowercase, ascii_uppercase, digits + "-'&.")
LIMIT = 20


@dataclass(frozen=True)
class Editor:
    draft: str
    mode: int = 0
    cursor: int = 0

    def turn(self, steps):
        return replace(self, cursor=(self.cursor + steps) % len(SETS[self.mode]))

    def switch(self):
        return replace(self, mode=(self.mode + 1) % len(SETS), cursor=0)

    def add(self, space=False):
        char = " " if space else SETS[self.mode][self.cursor]
        return replace(self, draft=(self.draft + char)[:LIMIT])

    def delete(self):
        return replace(self, draft=self.draft[:-1])

    def finish(self, saved, confirm):
        name = self.draft.strip()
        return (saved[0], name) if confirm and name else saved


if __name__ == "__main__":
    saved = (719, "Lanterns")
    draft = Editor("").switch().turn(3).add().switch().switch().add().turn(22).add().turn(-9).add()
    assert draft.draft == "Dawn"
    assert draft.add(space=True).switch().switch().turn(2).add().finish(saved, True) == (719, "Dawn 2")
    assert draft.delete().finish(saved, False) == saved
    assert draft.turn(17).draft == "Dawn"
    assert Editor("").delete().add(space=True).finish(saved, True) == saved
    assert Editor("x" * LIMIT).add().draft == "x" * LIMIT
    for mode, chars in enumerate(SETS):
        for index, char in enumerate(chars):
            e = Editor("", mode).turn(index - len(chars))
            assert e.add().draft == char
    print("Name editor passed: all glyphs, wraparound, mode changes, space, delete, limit, commit and cancel.")
