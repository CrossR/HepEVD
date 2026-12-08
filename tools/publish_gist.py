#!/usr/bin/env python3
"""
Get the states of a running HepEVD server ready to share as a GitHub Gist.

This:
  1. Asks the server to write out every state (/writeOutAllStates).
  2. Puts the info file and every state file into one folder, ready to upload.
  3. Once you have uploaded them to a new Gist (by hand, at
     https://gist.github.com), turns the Gist's URL into a link to view them
     on the hosted event display.

It never logs in to GitHub, or uploads anything itself: you do the upload.

The state files are found relative to the info file, so nothing needs editing
after the upload. They are also compressed (gzip, then base64, as Gists only
take text), which makes them several times smaller, and so faster to load.
The event display decompresses them as it loads them.

The server must be running on this machine, as it writes the files into its
own working directory.

Usage:
  python tools/publish_gist.py                    # Server on HEP_EVD_HOST / HEP_EVD_PORT
  python tools/publish_gist.py --port 5556        # If the server picked another port
  python tools/publish_gist.py --dir path/to/out  # Use files written earlier
  python tools/publish_gist.py --gist <Gist URL>  # Just make the link for a Gist
"""

import argparse
import base64
import gzip
import ipaddress
import json
import os
import re
import shlex
import shutil
import socket
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

INFO_FILE = "eventDisplayInfo.json"
DEFAULT_SITE = "https://crossr.github.io/HepEVD/"

# The Gist page fails on files much bigger than this, so those are added to
# the Gist with git instead.
LARGE_FILE_SIZE = 2_000_000


def fail(message):
    print(f"HepEVD: {message}", file=sys.stderr)
    sys.exit(1)


def check_local_host(host):
    """
    The server writes the files to its own folder, which this script then
    reads, so it has to be on this machine. Refuse any other host.
    """
    try:
        addresses = {info[4][0] for info in socket.getaddrinfo(host, None)}
    except socket.gaierror as e:
        fail(f"Could not look up the host {host} ({e}).")

    for address in addresses:
        ip = ipaddress.ip_address(address.split("%")[0])
        if not (ip.is_loopback or ip.is_unspecified):
            fail(f"The HepEVD server must be on this machine, but {host} is {address}. Use --host localhost.")


def write_out_states(host, port):
    """Ask the server to write out all states, returning the folder they went to."""
    check_local_host(host)

    # IPv6 addresses need brackets in a URL.
    url_host = f"[{host}]" if ":" in host else host
    url = f"http://{url_host}:{port}/writeOutAllStates"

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
        # State files must sit next to the info file. Anything else (a path,
        # or "..") could read files from elsewhere, and get them uploaded.
        file_name = state.get("file_name", "")
        if os.path.basename(file_name) != file_name or file_name in ("", ".", ".."):
            fail(f"Bad state file name in {info_path}: {file_name!r} (it should be just a file name).")

        state_path = os.path.join(directory, file_name)
        if not os.path.exists(state_path):
            fail(f"Missing state file: {state_path}")
        files.append(state_path)

    return files


def compress_files(files, out_dir):
    """
    Write compressed copies of the state files to out_dir, along with an info
    file that points at them. Returns the new list of files.

    Each state file is gzipped, then base64 encoded, and given a .gz.b64 suffix,
    which is how the event display knows to decompress it.
    """
    info_path, state_paths = files[0], files[1:]

    with open(info_path) as f:
        info = json.load(f)

    compressed = []
    for state, state_path in zip(info["states"], state_paths):
        state["file_name"] = os.path.basename(state_path) + ".gz.b64"
        out_path = os.path.join(out_dir, state["file_name"])

        with open(state_path, "rb") as f_in, open(out_path, "wb") as f_out:
            # Split over lines (76 characters each), rather than one huge line.
            f_out.write(base64.encodebytes(gzip.compress(f_in.read(), compresslevel=9)))

        compressed.append(out_path)

    out_info_path = os.path.join(out_dir, INFO_FILE)
    with open(out_info_path, "w") as f:
        json.dump(info, f, indent=4)

    return [out_info_path] + compressed


def copy_files(files, out_dir):
    """Copy the files to out_dir as they are, returning the new list of files."""
    copied = []
    for path in files:
        out_path = os.path.join(out_dir, os.path.basename(path))
        shutil.copyfile(path, out_path)
        copied.append(out_path)
    return copied


def gist_id_from_url(url):
    """
    Get "<user>/<id>" from a Gist's URL, i.e. https://gist.github.com/<user>/<id>
    (or a raw URL of one of its files, or just "<user>/<id>").
    """
    match = re.match(
        r"^(?:https?://gist\.github(?:usercontent)?\.com/)?([\w-]+)/([0-9a-f]+)(?:[/#?].*)?$",
        url.strip(),
        re.IGNORECASE,
    )
    if not match:
        fail(f"That doesn't look like a Gist URL (https://gist.github.com/<user>/<id>): {url}")
    return f"{match.group(1)}/{match.group(2)}"


def viewer_link(site, gist):
    return f"{site}?gist={gist}"


def has_large_files(files):
    return any(os.path.getsize(path) > LARGE_FILE_SIZE for path in files)


def print_git_steps(gist, out_dir, files):
    """
    Print how to add the state files to a Gist with git. The Gist page fails on
    large files, but a Gist is also a git repository, which can take them.
    """
    gist_id = gist.split("/")[1]
    clone_dir = os.path.join(out_dir, "gist")
    state_files = " ".join(shlex.quote(os.path.abspath(path)) for path in files[1:])

    print(
        "\nNow add the state files to the Gist with git (this uses your usual git"
        "\nlogin, i.e. SSH keys):"
        f"\n  git clone git@gist.github.com:{gist_id}.git {shlex.quote(clone_dir)}"
        f"\n  cp {state_files} {shlex.quote(clone_dir)}"
        f"\n  cd {shlex.quote(clone_dir)} && git add . && git commit -m 'Add event display states.' && git push"
        f"\n(Or clone https://gist.github.com/{gist_id}.git, if you use HTTPS for git.)"
    )


def print_result(site, gist, out_dir, files):
    """Print the event display link, plus the git steps if they are needed."""
    if has_large_files(files):
        print_git_steps(gist, out_dir, files)
        print(f"\nOnce pushed, the event display is at: {viewer_link(site, gist)}")
    else:
        print(f"\nEvent display: {viewer_link(site, gist)}")


def main():
    parser = argparse.ArgumentParser(
        description="Get HepEVD states ready to share as a GitHub Gist, for the hosted event display."
    )
    parser.add_argument("--host", default=os.environ.get("HEP_EVD_HOST", "localhost"))
    parser.add_argument("--port", type=int, default=int(os.environ.get("HEP_EVD_PORT", "5555")))
    parser.add_argument("--dir", help="Use files already written to this folder, rather than asking the server.")
    parser.add_argument("--out", help="The folder to put the files to upload in (default: a new hepevd_gist_<time> folder).")
    parser.add_argument("--gist", help="Just print the event display link for this Gist URL (with --out, plus the git steps for large files).")
    parser.add_argument("--site", default=DEFAULT_SITE, help=f"The hosted event display (default: {DEFAULT_SITE}).")
    parser.add_argument("--no-compress", action="store_true", help="Keep the state files as plain JSON.")
    args = parser.parse_args()

    if args.gist:
        gist = gist_id_from_url(args.gist)
        if args.out:
            print_result(args.site, gist, os.path.abspath(args.out), get_files(args.out))
        else:
            print(viewer_link(args.site, gist))
        return

    directory = args.dir if args.dir else write_out_states(args.host, args.port)
    files = get_files(directory)

    num_states = len(files) - 1
    print(f"Found {num_states} state{'s' if num_states != 1 else ''} in {directory}.")

    out_dir = os.path.abspath(args.out or time.strftime("hepevd_gist_%Y%m%d_%H%M%S"))
    if os.path.exists(out_dir) and os.listdir(out_dir):
        fail(f"{out_dir} already exists, and isn't empty. Pick another folder with --out.")
    os.makedirs(out_dir, exist_ok=True)

    files = copy_files(files, out_dir) if args.no_compress else compress_files(files, out_dir)

    total_size = 0
    print(f"\nFiles to upload, in {out_dir}:")
    for path in files:
        size = os.path.getsize(path)
        total_size += size
        print(f"  {os.path.basename(path)} ({size / 1e6:.1f} MB)")
    print(f"Total: {total_size / 1e6:.1f} MB")

    if has_large_files(files):
        print(
            f"\nSome of these files are over {LARGE_FILE_SIZE / 1e6:.0f} MB, which is too big for the"
            "\nGist page, so they will be added with git instead. To share them:"
            f"\n  1. Open https://gist.github.com, and drag only {INFO_FILE} onto the page."
        )
    else:
        print("\nTo share them:\n  1. Open https://gist.github.com, and drag every file above onto the page.")

    print(
        "  2. Create the Gist (secret Gists can still be viewed by anyone with the link)."
        "\n  3. Copy its URL (https://gist.github.com/<user>/<id>)."
    )

    if not sys.stdin.isatty():
        print(f"\nThen run: python {sys.argv[0]} --gist <Gist URL> --out {shlex.quote(out_dir)}")
        return

    try:
        url = input("\nPaste the Gist URL here (or press Enter to stop): ").strip()
    except (EOFError, KeyboardInterrupt):
        print()
        return

    if not url:
        print(f"Later, run: python {sys.argv[0]} --gist <Gist URL> --out {shlex.quote(out_dir)}")
        return

    print_result(args.site, gist_id_from_url(url), out_dir, files)


if __name__ == "__main__":
    main()
