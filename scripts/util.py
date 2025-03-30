import subprocess
from pathlib import Path

project_root = Path(__file__).parent.parent


def save_git_commit_hash(output_folder: Path):
    """Save the current git commit hash to a file."""
    git_hash = (
        subprocess.check_output(["git", "rev-parse", "HEAD"]).decode("ascii").strip()
    )
    output_path = Path(output_folder) / "git-commit.hash"
    output_path.write_text(f"{git_hash}\n")


def build_project():
    """Rebuild the project using CMake."""
    build_dir = project_root / "out/build/release"

    # Remove the build directory if it exists
    # if build_dir.exists():
    #     build_dir.unlink(missing_ok=True)

    print("\rBuilding the project...", end="", flush=True)

    # Configure the project using CMake
    status_sum = subprocess.run(
        ["cmake", "--preset", "release", "-S", str(project_root)],
        stdout=subprocess.DEVNULL,
    ).returncode

    # Build the project using CMake
    status_sum += subprocess.run(
        ["cmake", "--build", str(build_dir), "--target", "2ECVRP"],
        stdout=subprocess.DEVNULL,
    ).returncode

    if status_sum > 0:  # some error happened
        raise Exception("There was an error building the project.")

    print("\r                                     ", end="")
