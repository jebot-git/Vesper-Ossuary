#!/usr/bin/env python3
"""Ask Typesafe Jev to select one of a fixed set of routing choices."""
import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.request

ENDPOINT = "https://api.typesafe.ai/v1/systemone"


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=("tool", "path", "retry"))
    parser.add_argument("--state", required=True, help="Brief, abstract, non-sensitive state")
    parser.add_argument("--choice", action="append", required=True, metavar="ID=DESCRIPTION")
    args = parser.parse_args(argv)
    choices = {}
    for item in args.choice:
        ident, sep, description = item.partition("=")
        if not sep or not re.fullmatch(r"[A-Za-z0-9_.-]+", ident) or not description.strip() or ident in choices:
            parser.error("choices must have unique, nonempty IDs and descriptions")
        choices[ident] = description.strip()
    if len(choices) < 2 or not args.state.strip():
        parser.error("a nonempty state and at least two unique choices are required")
    key = os.environ.get("TYPESAFE_API_KEY", "").strip()
    if not key:
        print("jev_route: TYPESAFE_API_KEY is not set", file=sys.stderr)
        return 1
    payload = {
        "model": "jev-latest",
        "state": args.state.strip(),
        "questions": {"route": {"type": "choice", "instructions": "Select exactly one " + args.kind + " from the supplied choices.", "criteria": choices}},
    }
    try:
        request = urllib.request.Request(ENDPOINT, data=json.dumps(payload).encode("utf-8"), headers={"Authorization": "Bearer " + key, "Content-Type": "application/json"}, method="POST")
        with urllib.request.build_opener(NoRedirect()).open(request, timeout=15) as response:
            result = json.load(response)
        route = result["answers"]["route"]
        choice = route["choice"]
        if route["type"] != "choice" or not isinstance(choice, str) or choice not in choices:
            raise ValueError("invalid choice")
    except (urllib.error.URLError, OSError, ValueError, KeyError, TypeError, UnicodeError):
        print("jev_route: routing service unavailable or returned an invalid response", file=sys.stderr)
        return 1
    print(choice)
    return 0


if __name__ == "__main__":
    sys.exit(main())
