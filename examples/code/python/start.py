"""Prints the library version and the default of an option.

Guide: Getting started."""

import biyos

print("biyos", biyos.version())

with biyos.Env() as env:
    print("maxtime", env.getopt("maxtime"))
