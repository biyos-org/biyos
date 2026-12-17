import argparse
import posixpath
import re
import subprocess
import sys
from pathlib import Path

OWNER = "library"
NESTED = "interfaces"
PYTHON = "pyproject.toml"
JULIA = "Project.toml"
DRIVERS = (".github/", "tools/ci/")
CHANGES = "tools/ci/changes.py"
CMAKE = re.compile(r"(^|/)(CMakeLists\.txt|[^/]+\.cmake)$")
LINKED = re.compile(r"\bbiyos::")
PACKAGE = re.compile(r"\bfind_package\(\s*biyos\b", re.IGNORECASE)
PROJECT = re.compile(r"\bproject\(", re.IGNORECASE)
SUBDIRECTORY = re.compile(
    r"\badd_subdirectory\(\s*\"?([^\s\")]+)", re.IGNORECASE
)
SOURCES = "names the library sources"
ROUTE = "routes a job on part of a library folder"
SIBLING = "reaches into another component"


def library_pattern(folder):
    joined = rf"library[\"')]*\s*/\s*[\"']{folder}[\"']"
    return rf"library/{folder}\b|{joined}"


TEXT = {
    "names the internal target": r"\bbiyos_internal\b",
    SOURCES: library_pattern("src"),
    "names the library bench": library_pattern("bench"),
    "names a build tree": r"\bbuild[\w-]*/",
    "walks up through ../..": r"\.\./\.\.",
    "walks up through parents[N]": r"\bparents\[\d+\]",
    "walks up through .parent.parent": r"\.parent\.parent\b",
}
INSIDE = {"names the library folder": r"\blibrary/"}
ROUTES = {ROUTE: r"[\"']library/src/(?!\*[\"'])"}
ALLOWED = {}


def tracked(root):
    command = ["git", "-C", str(root), "ls-files", "-z"]
    command += ["--cached", "--others", "--exclude-standard"]
    done = subprocess.run(
        command, capture_output=True, encoding="utf-8", check=True
    )
    paths = set(done.stdout.split("\0")) - {""}
    return sorted(path for path in paths if (root / path).is_file())


def text_of(root, path):
    try:
        return (root / path).read_bytes().decode()
    except UnicodeDecodeError:
        return ""


def component_of(path):
    parts = path.split("/")
    depth = 2 if parts[0] == NESTED and len(parts) > 2 else 1
    return "/".join(parts[:depth])


def top_cmake(component):
    return f"{component}/CMakeLists.txt"


def project_file(root, path):
    name = posixpath.basename(path)
    if name in (PYTHON, JULIA):
        return True
    if not CMAKE.search(path):
        return False
    text = text_of(root, path)
    if PACKAGE.search(text):
        return True
    return name == "CMakeLists.txt" and bool(PROJECT.search(text))


def found_by(root, path):
    component = component_of(path)
    if path == top_cmake(component):
        return True
    nested = path.startswith(f"{NESTED}/")
    return nested and project_file(root, path)


def components(root, paths):
    found = {component_of(path) for path in paths if found_by(root, path)}
    return sorted(found - {OWNER})


def matching(root, path, rules):
    lines = text_of(root, path).splitlines()
    return [
        (path, message, number)
        for number, line in enumerate(lines, 1)
        for message, pattern in rules.items()
        if re.search(pattern, line)
    ]


def scanned(path):
    return component_of(path) != OWNER and not path.startswith(DRIVERS)


def inside_rules(component, found):
    others = [other for other in found if other != component]
    siblings = "|".join(re.escape(other) for other in others)
    rules = dict(INSIDE)
    if siblings:
        rules[SIBLING] = rf"\.\./({siblings})/"
    return rules


def unpackaged(root, component, cmakes):
    top = top_cmake(component)
    if not any(LINKED.search(text_of(root, path)) for path in cmakes):
        return []
    if PACKAGE.search(text_of(root, top)):
        return []
    return [(top, "links biyos:: without find_package(biyos)", 0)]


def leaves(component, path, folder):
    if folder.startswith("$"):
        return True
    added = posixpath.normpath(posixpath.join(posixpath.dirname(path), folder))
    return added != component and not added.startswith(f"{component}/")


def escaping(root, component, path):
    return [
        (path, f"adds {folder}, outside {component}", 0)
        for folder in SUBDIRECTORY.findall(text_of(root, path))
        if leaves(component, path, folder)
    ]


def structure(root, paths, component):
    cmakes = [
        path
        for path in paths
        if CMAKE.search(path) and component_of(path) == component
    ]
    problems = unpackaged(root, component, cmakes)
    for path in cmakes:
        problems += escaping(root, component, path)
    return problems


def nested_project(root, path, owners):
    component = component_of(path)
    folder = posixpath.dirname(path)
    if component not in owners or folder == component:
        return None
    if not project_file(root, path):
        return None
    return folder, component


def nesting(root, paths, found):
    owners = {*found, OWNER}
    folders = {nested_project(root, path, owners) for path in paths}
    return [
        (folder, f"holds a project inside {component}", 0)
        for folder, component in sorted(folders - {None})
    ]


def breaches(root):
    paths = tracked(root)
    found = components(root, paths)
    inside = {component: inside_rules(component, found) for component in found}
    problems = nesting(root, paths, found)
    for component in found:
        problems += structure(root, paths, component)
    for path in paths:
        component = component_of(path)
        if scanned(path):
            problems += matching(root, path, TEXT)
        if component in inside:
            problems += matching(root, path, inside[component])
    if CHANGES in paths:
        problems += matching(root, CHANGES, ROUTES)
    return problems


def check(root, allowed):
    found = breaches(root)
    pairs = {(path, message) for path, message, _ in found}
    kept = [breach for breach in found if breach[:2] not in allowed]
    stale = [
        (path, f"allowed, but no longer {message}", 0)
        for path, message in sorted(allowed)
        if (path, message) not in pairs
    ]
    return kept + stale


def described(breach):
    path, message, line = breach
    where = f"{path}:{line}" if line else path
    return f"{where}: {message}"


def arguments():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, required=True)
    return parser.parse_args()


def main():
    problems = check(arguments().root, ALLOWED)
    for problem in problems:
        print(described(problem))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
