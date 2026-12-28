#!/usr/bin/env python3
"""Lists the strums that two versions of Blunder judge differently (see `./validate.sh --compare`)."""
import sys


def read(path):
    out = {}
    for line in open(path, encoding="utf-8"):
        engine, strum, verdict, said = line.rstrip("\n").split("\t")
        out[engine, strum] = verdict, said
    return out


def main(old_path, new_path, commit):
    old, new = read(old_path), read(new_path)
    names = {"neural": "Usual listening", "strings": "Backup listening"}
    for engine in names:
        keys = [k for k in dict.fromkeys([*old, *new]) if k[0] == engine]
        verdicts, words = [], []
        for k in keys:
            before, after = old.get(k, ("not judged", "")), new.get(k, ("not judged", ""))
            if before[0] != after[0]:
                verdicts.append(f"  {k[1]}: {before[0]} -> {after[0]}  {after[1]}")
            elif before[1] != after[1]:
                words.append(f"  {k[1]}: {after[0]}\n    was: {before[1] or 'nothing'}\n    now: {after[1] or 'nothing'}")
        print(f"{names[engine]}: {len(keys)} strums, {len(verdicts)} judged differently since {commit}, {len(words)} only said differently")
        print("\n".join(verdicts + words), end="\n" if verdicts or words else "")


if __name__ == "__main__":
    main(*sys.argv[1:4])
