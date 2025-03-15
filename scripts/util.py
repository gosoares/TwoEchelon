import os
import subprocess

script_dir = os.path.dirname(os.path.abspath(__file__))
project_root = os.path.dirname(script_dir)


def save_git_commit_hash(output_folder: str):
    """Save the current git commit hash to a file."""

    git_hash = (
        subprocess.check_output(["git", "rev-parse", "HEAD"]).decode("ascii").strip()
    )
    print(git_hash, file=open("{}/git-commit.hash".format(output_folder), "w"))


def build_project():
    """Rebuild the project using CMake."""
    build_dir = os.path.join(project_root, "out/build/release")

    # Remove the build directory if it exists
    # subprocess.run(
    #     ["rm -rf {}".format(build_dir)],
    #     stdout=subprocess.DEVNULL,
    #     shell=True,
    # )

    print("\rBuilding the project...", end="", flush=True)

    # Configure the project using CMake
    status_sum = subprocess.run(
        ["cmake --preset release -S {}".format(project_root)],
        stdout=subprocess.DEVNULL,
        shell=True,
    ).returncode

    # Build the project using CMake
    status_sum += subprocess.run(
        ["cmake --build {} --target 2ECVRP".format(build_dir)],
        stdout=subprocess.DEVNULL,
        shell=True,
    ).returncode

    if status_sum > 0:  # some error happened
        raise Exception("There was an error building the project.")

    print("\r                                     ", end="")
