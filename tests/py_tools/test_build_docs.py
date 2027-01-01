"""The Linux build guide must keep naming every external prerequisite.

`docs/build-from-source.md` is the step-by-step setup for contributors who
have never built the project. README/CONTRIBUTING are the entry points, so a
dependency that drops out of the guide -- or a stale entry point -- fails
here instead of costing the next contributor a day.

Also guards the repo hygiene rule: the FNA platform writes `diag-*.txt`
markers into its working directory, and they must never be tracked.
"""

import os
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

REQUIRED_TOKENS = (
    "uwp-crossbuild",
    "UWP_CROSSBUILD",
    "xwin",
    "LLVM 19",
    "clang-cl",
    "lld-link",
    "makemsix",
    "osslsigncode",
    "Pillow",
    "Mono 6.8",
    "mcs",
    "monodis",
    "CMake",
    "SDL2",
    "Vulkan",
    "libvulkan-dev",
    "mesa-vulkan-drivers",
    "Lavapipe",
)


def read(rel):
    with open(os.path.join(REPO, rel), encoding="utf-8") as f:
        return f.read()


class BuildDocsTest(unittest.TestCase):
    def test_guide_names_every_prerequisite(self):
        text = read("docs/build-from-source.md")
        missing = [token for token in REQUIRED_TOKENS if token not in text]
        self.assertEqual(missing, [], "build guide missing: %s" % ", ".join(missing))

    def test_entry_points_link_the_guide(self):
        for rel in ("README.md", "CONTRIBUTING.md",
                    "docs/maintainer-handbook.md"):
            self.assertIn("docs/build-from-source.md", read(rel),
                          "%s must link docs/build-from-source.md" % rel)

    def test_no_tracked_root_diagnostics(self):
        out = subprocess.run(
            ["git", "-C", REPO, "ls-files", "-z", "--", "diag-*.txt"],
            check=True, capture_output=True, text=True).stdout
        found = [p for p in out.split("\0") if p and "/" not in p]
        self.assertEqual(found, [],
                         "tracked runtime diag-*.txt markers must be removed; "
                         "they are ignored, never source")

    def test_gitignore_covers_root_diagnostics(self):
        self.assertIn("/diag-*.txt", read(".gitignore"))


if __name__ == "__main__":
    unittest.main()
