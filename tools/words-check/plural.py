"""Plural rules as native/client/words/plural.h reads them: the same notation, the same answers. Both readers are held to
native/tests/client/fixtures/plurals.json."""
import re

FORMS = ("zero", "one", "two", "few", "many")
OTHER = "other"
LONGEST = 400
RELATION = re.compile(r" *([nivwftec])(?: *% *(\d{1,9}))? *(!?=) *((?:\d{1,9})(?: *\.\. *\d{1,9})?(?: *, *\d{1,9}(?: *\.\. *\d{1,9})?)*) *")


def read(text):
    """The rule as [[(operand, modulo, equal, [(from, to)])]]: any of these, each all of its relations. None: no rule."""
    if not isinstance(text, str) or not text or len(text) > LONGEST:
        return None
    anyof = []
    for part in re.split(r"(?<= )or(?= )", text):
        allof = []
        for relation in re.split(r"(?<= )and(?= )", part):
            m = RELATION.fullmatch(relation)
            if not m or (m[2] is not None and int(m[2]) == 0):
                return None
            ranges = []
            for piece in m[4].split(","):
                ends = [int(x) for x in piece.split("..")]
                if ends[-1] < ends[0]:
                    return None
                ranges.append((ends[0], ends[-1]))
            allof.append((m[1], int(m[2] or 0), m[3] == "=", ranges))
        anyof.append(allof)
    return anyof


def number(shown):
    """The operands of a number as it is shown ("1.50")."""
    whole, _, fraction = shown.lstrip("-").partition(".")
    short = fraction.rstrip("0")
    return {"n": float(shown.lstrip("-")), "i": int(whole), "v": len(fraction), "w": len(short), "f": int(fraction or 0), "t": int(short or 0), "e": 0, "c": 0}


def holds(rule, operands):
    def relation(r):
        operand, modulo, equal, ranges = r
        left = operands[operand] % modulo if modulo else operands[operand]
        return any(a <= left <= b and left == int(left) for a, b in ranges) == equal
    return any(all(relation(r) for r in allof) for allof in rule)


def form(rules, shown):
    """The form of a shown number; `rules`: {form: rule as read}."""
    operands = number(shown)
    return next((f for f in FORMS if f in rules and holds(rules[f], operands)), OTHER)


def forms(rules):
    return [f for f in FORMS if f in rules] + [OTHER]


def single(rules, wanted):
    """Whether the form is that of one single number, so that its text may leave the number out."""
    if wanted == OTHER:
        return False
    numbers = [str(n) for n in range(1201)] + [f"{t // 10}.{t % 10}" for t in range(1, 31) if t % 10]
    return sum(form(rules, n) == wanted for n in numbers) == 1


def example(rules, wanted):
    """A few numbers of a form, for the one who writes its text."""
    numbers = [str(n) for n in range(201)] + ["0.5", "1.0", "1.5"]
    return [n for n in numbers if form(rules, n) == wanted][:5]
