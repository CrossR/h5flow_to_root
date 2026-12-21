"""Check that two output ROOT files are identical.

Used to check this reader against the original conversion, or against its own
output from before a change. Exits with a non-zero status if they differ.

Needs: awkward, numpy, uproot
"""

import sys

import awkward as ak
import numpy as np
import uproot

TREE_NAME = "events"


def flatten(array):
    """Split a nested array into its list lengths at each depth, and its values."""
    lengths = []
    while array.ndim > 1:
        lengths.append(ak.to_numpy(ak.flatten(ak.num(array, axis=1), axis=None)))
        array = ak.flatten(array, axis=1)
    return lengths, ak.to_numpy(array)


def difference(expected, actual):
    """Describe how two branches differ, or return None if they are identical."""
    if len(expected) != len(actual):
        return f"{len(expected)} events vs {len(actual)}"

    lengths_a, values_a = flatten(expected)
    lengths_b, values_b = flatten(actual)

    if len(lengths_a) != len(lengths_b):
        return "different levels of nesting"

    for depth, (a, b) in enumerate(zip(lengths_a, lengths_b), start=1):
        if not np.array_equal(a, b):
            return f"list lengths differ at depth {depth} ({len(values_a)} values vs {len(values_b)})"

    is_float = values_a.dtype.kind == "f"
    if np.array_equal(values_a, values_b, equal_nan=is_float):
        return None

    different = values_a != values_b
    if is_float:
        different &= ~(np.isnan(values_a) & np.isnan(values_b))
    first = np.argmax(different)

    return f"{different.sum()} of {len(values_a)} values differ, first: {values_a[first]} vs {values_b[first]}"


def main():
    if len(sys.argv) != 3:
        print("Usage: python compare.py <expected.root> <actual.root>")
        return 2

    expected_path, actual_path = sys.argv[1], sys.argv[2]
    failures = 0

    with uproot.open(expected_path) as f1, uproot.open(actual_path) as f2:
        expected, actual = f1[TREE_NAME], f2[TREE_NAME]
        expected_types, actual_types = expected.typenames(), actual.typenames()

        for name in sorted(set(expected.keys()) | set(actual.keys())):
            if name not in actual.keys():
                problem = f"missing from {actual_path}"
            elif name not in expected.keys():
                problem = f"missing from {expected_path}"
            elif expected_types[name] != actual_types[name]:
                problem = f"type is {expected_types[name]} vs {actual_types[name]}"
            else:
                problem = difference(expected[name].array(), actual[name].array())

            if problem:
                print(f"FAIL {name}: {problem}")
                failures += 1

        total = len(set(expected.keys()) | set(actual.keys()))

    if failures:
        print(f"{failures} of {total} branches differ.")
        return 1

    print(f"All {total} branches are identical.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
