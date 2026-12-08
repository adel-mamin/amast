#!/usr/bin/env python3

#
# The MIT License (MIT)
#
# Copyright (c) Adel Mamin
#
# Source: https://github.com/adel-mamin/amast
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#

import os
import subprocess
import argparse
import re

def get_sizes(library_path, nm="nm"):
    """Sum code and data symbol sizes using the target's nm utility."""
    result = subprocess.run(
        [nm, "--defined-only", "--print-size", "--size-sort", library_path],
        capture_output=True, text=True, check=True,
    )

    code_size = 0
    data_size = 0

    for line in result.stdout.splitlines():
        fields = line.split()
        if not fields or line.endswith(":"):
            # Archive member headers and empty lines.
            continue
        size = int(fields[1], 16)
        section_type = fields[2].lower()

        if section_type == "t":
            code_size += size
        elif section_type in {"d", "b", "r"}:
            data_size += size

    return code_size / 1024, data_size / 1024

def extract_name(lib_name):
    # Use a regex to extract the substring between 'lib' and '.a'
    match = re.match(r'lib(.*)\.a', lib_name)
    if match:
        return match.group(1)
    return None  # If the string doesn't match the expected pattern

def generate_rst_table(output_file, libraries, nm="nm"):
    """
    Generates an RST table with library names and their sizes.
    """
    table_header = (
        "Library name | Code size [kB] | Data size [kB]\n"
        "-------------|----------------|---------------\n"
    )

    libraries.sort()
    rows = []
    for library in libraries:
        library_name = extract_name(os.path.basename(library))
        code_size, data_size = get_sizes(library, nm)
        rows.append(f"{library_name} | {code_size:.2f} | {data_size:.2f}")

    # Write the table to the output file
    with open(output_file, "w") as f:
        f.write(table_header)
        f.write("\n".join(rows) + "\n")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description="Generate RST table for static libraries.")
    parser.add_argument("--nm", default="nm",
                        help="Path to the target nm executable.")
    parser.add_argument("output_file",
                        help="Path to the output RST file.")
    parser.add_argument("libraries", nargs="+",
                        help="List of static library files with full paths.")

    args = parser.parse_args()

    try:
        generate_rst_table(args.output_file, args.libraries, args.nm)
    except subprocess.CalledProcessError as e:
        parser.exit(1, f"{e}: {e.stderr.strip()}\n")
    except (OSError, ValueError, IndexError) as e:
        parser.exit(1, f"Failed to generate library sizes: {e}\n")
