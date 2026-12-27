"""Numerically check the actual ParsedFunction blocks from the E07L tour."""
import ast
import math
import operator
from pathlib import Path
import re
import sys

OPERATORS = {
    ast.Add: operator.add,
    ast.Sub: operator.sub,
    ast.Mult: operator.mul,
    ast.Div: operator.truediv,
    ast.Lt: operator.lt,
}
FUNCTIONS = {"sin": math.sin, "cos": math.cos, "exp": math.exp, "min": min}


def evaluate(node, t):
    """Interpret just the numerical subset emitted for these three amplitudes."""
    if isinstance(node, ast.Constant) and type(node.value) in (int, float):
        return node.value
    if isinstance(node, ast.Name) and node.id == "t":
        return t
    if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.USub):
        return -evaluate(node.operand, t)
    if isinstance(node, ast.BinOp):
        return OPERATORS[type(node.op)](evaluate(node.left, t), evaluate(node.right, t))
    if isinstance(node, ast.Compare) and len(node.ops) == 1:
        return OPERATORS[type(node.ops[0])](
            evaluate(node.left, t), evaluate(node.comparators[0], t)
        )
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and not node.keywords:
        if node.func.id == "choose":
            condition, yes, no = node.args
            return evaluate(yes if evaluate(condition, t) else no, t)
        return FUNCTIONS[node.func.id](*(evaluate(arg, t) for arg in node.args))
    raise ValueError(ast.dump(node))


def expected(stage, t):
    edited = stage != "before"
    u = t + (1 if stage == "hold" else 0) - 0.5
    beat = -10.0
    if u > 0:
        # Check modulation using the sum/difference frequency identity.
        beat -= (20 if edited else 10) * (
            math.cos(math.pi * u / 2) - math.cos(3 * math.pi * u / 2)
        )
    values = {"Beat": beat}
    if stage != "hold":
        angle = math.pi * (min(t, 1) - 0.5)
        wave = 30.0
        if angle >= 0:
            wave += 60 * math.cos(angle) + (60 if edited else 30) * math.sin(angle)
            wave += 15 * math.sin(2 * angle)
        values["Wave"] = wave
        dt = min(t, 3) - 2.25
        values["Fade"] = 0 if dt < 0 else 60 * math.exp(-dt / (1 if edited else 0.5))
    if edited:
        values["Check"] = (math.cos(2 * t) - 0.25 * math.cos(4 * t)
                           + 0.5 * math.sin(4 * t)) if t >= 0 else 0
    if stage == "swapped":
        del values["Wave"]
        values["Assigned"] = 120 * values["Check"]
    return values


def verify(directory):
    times = [i / 32 for i in range(-8, 137)]
    for stage in ("before", "swapped", "combined", "hold"):
        text = (directory / f"analytic-{stage}.i").read_text(encoding="utf-8")
        blocks = re.findall(
            r"\[(gmp_cf_\d+|Check)\]\s+type = ParsedFunction\s+expression = '([^']+)'",
            text,
        )
        reference = [expected(stage, t) for t in times]
        unmatched = set(reference[0])
        for name, expression in blocks:
            tree = ast.parse(expression.replace("if(", "choose("), mode="eval").body
            samples = [evaluate(tree, t) for t in times]
            matches = [k for k in unmatched if all(
                math.isclose(v, row[k], rel_tol=1e-12, abs_tol=1e-12)
                for v, row in zip(samples, reference)
            )]
            if len(matches) != 1:
                raise ValueError(f"{stage} {name} unexpected formula {expression}")
            unmatched.remove(matches[0])
            print("E07L", stage, name, matches[0], "PASS", len(times), "formula samples")
        if unmatched:
            raise ValueError(f"{stage} missing {unmatched}")


if __name__ == "__main__":
    verify(Path(sys.argv[1]))
