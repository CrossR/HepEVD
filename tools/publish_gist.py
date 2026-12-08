#!/usr/bin/env python3
"""
Publish the states of a running HepEVD server as a public event display.

This:
  1. Asks the server to write out every state (/writeOutAllStates).
  2. Uploads the info file and every state file to one GitHub Gist (via `gh`).
  3. Prints a link to view them on the hosted event display.

The state files are found relative to the info file, so nothing needs editing
after the upload.

Requirements: the GitHub CLI (`gh`), logged in (`gh auth login`), and the
server must be running on this machine, as it writes the files into its own
working directory.

Usage:
  python tools/publish_gist.py                    # Server on HEP_EVD_HOST / HEP_EVD_PORT
  python tools/publish_gist.py --port 5556        # If the server picked another port
  python tools/publish_gist.py --dir path/to/out  # Upload files written earlier
  python tools/publish_gist.py --dry-run          # Show what would be uploaded
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request

INFO_FILE = "eventDisplayInfo.json"
DEFAULT_SITE = "https://crossr.github.io/HepEVD/"


def fail(message):
    print(f"HepEVD: {message}", file=sys.stderr)
    sys.exit(1)


def write_out_states(host, port):
    """Ask the server to write out all states, returning the folder they went to."""
    url = f"http://{host}:{port}/writeOutAllStates"

    try:
        with urllib.request.urlopen(url, timeout=60) as response:
            message = response.read().decode()
    except (urllib.error.URLError, OSError) as e:
        fail(f"Could not reach the HepEVD server at {url} ({e}). Is it running?")

    # The server replies with "Wrote out event display state files to <dir>".
    match = re.search(r" to (.+)$", message.strip())
    if not match:
        fail(f"Unexpected reply from the server: {message}")

    return match.group(1)


def get_files(directory):
    """Get the info file, plus every state file it lists."""
    info_path = os.path.join(directory, INFO_FILE)

    try:
        with open(info_path) as f:
            info = json.load(f)
    except (OSError, json.JSONDecodeError) as e:
        fail(f"Could not read {info_path} ({e}).")

    if not info.get("states"):
        fail("There are no states to publish (are they all empty?).")

    files = [info_path]
    for state in info["states"]:
        state_path = os.path.join(directory, state["file_name"])
        if not os.path.exists(state_path):
            fail(f"Missing state file: {state_path}")
        files.append(state_path)

    return files


def create_gist(files, description, public):
    """Upload the files to a new Gist, returning the raw URL of the info file."""
    if shutil.which("gh") is None:
        fail("The GitHub CLI (gh) is needed: https://cli.github.com, then run `gh auth login`.")

    command = ["gh", "gist", "create", "--desc", description]
    if public:
        command.append("--public")
    command += files

    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        fail(f"Failed to create the Gist:\n{result.stderr}")

    # gh prints the Gist URL last, i.e. https://gist.github.com/<user>/<id>.
    gist_url = result.stdout.strip().splitlines()[-1]
    gist_id = gist_url.rstrip("/").split("/")[-1]

    # Use the raw URL for this exact revision, so the link always shows what was
    # uploaded. The state files are found next to it, in the same revision.
    result = subprocess.run(
        ["gh", "api", f"gists/{gist_id}", "--jq", f'.files["{INFO_FILE}"].raw_url'],
        capture_output=True,
        text=True,
    )
    raw_url = result.stdout.strip()
    if result.returncode != 0 or not raw_url:
        fail(f"Created {gist_url}, but could not get its raw URL:\n{result.stderr}")

    return gist_url, raw_url


def main():
    parser = argparse.ArgumentParser(
        description="Publish HepEVD states to a GitHub Gist, for the hosted event display."
    )
    parser.add_argument("--host", default=os.environ.get("HEP_EVD_HOST", "localhost"))
    parser.add_argument("--port", default=os.environ.get("HEP_EVD_PORT", "5555"))
    parser.add_argument("--dir", help="Upload files already written to this folder, rather than asking the server.")
    parser.add_argument("--desc", default="HepEVD event display", help="The Gist description.")
    parser.add_argument("--public", action="store_true", help="Make the Gist public (default: secret, but viewable by link).")
    parser.add_argument("--site", default=DEFAULT_SITE, help=f"The hosted event display (default: {DEFAULT_SITE}).")
    parser.add_argument("--dry-run", action="store_true", help="List the files that would be uploaded, and stop.")
    args = parser.parse_args()

    directory = args.dir if args.dir else write_out_states(args.host, args.port)
    files = get_files(directory)

    num_states = len(files) - 1
    print(f"Found {num_states} state{'s' if num_states != 1 else ''} in {directory}:")
    for path in files:
        print(f"  {os.path.basename(path)} ({os.path.getsize(path) / 1e6:.1f} MB)")

    if args.dry_run:
        return

    gist_url, raw_url = create_gist(files, args.desc, args.public)

    print(f"\nGist: {gist_url}")
    print(f"Event display: {args.site}?data={urllib.parse.quote(raw_url, safe=':/')}")


if __name__ == "__main__":
    main()
