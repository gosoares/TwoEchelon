# Performance Profiling Guide

## Prerequisites

1. Linux system with `perf` tools installed:
   ```bash
   sudo apt install linux-tools-common linux-tools-generic
   ```

2. Proper perf event access rights:
   ```bash
   # Temporary setting (until reboot)
   sudo sysctl -w kernel.perf_event_paranoid=1

   # Permanent setting
   echo "kernel.perf_event_paranoid=1" | sudo tee -a /etc/sysctl.conf
   sudo sysctl -p
   ```

## Running the Profile

### Using CMake Workflow (Recommended)
```bash
# Run the complete profiling workflow
cmake --workflow --preset profile

# The flamegraph will be generated at:
out/build/profile/flamegraph.svg
```

### Manual Steps
```bash
# Configure and build with profiling support
cmake --preset=profile
cmake --build --preset=profile

# Run profiling and generate flamegraph
cmake --build --preset=profile --target profile

# View detailed perf report
cmake --build --preset=profile --target perf-report
```

## Viewing Results

1. Open the flamegraph in a browser for interactive analysis:
   ```bash
   firefox out/build/profile/flamegraph.svg
   ```

2. Interactive flamegraph features:
   - Click on a function block to zoom in
   - Right-click to zoom out
   - Use the search box (top right) to highlight specific functions
   - Hover over blocks to see detailed information
   - Double-click to reset the view

## Customizing the Profile

1. To profile a different instance, modify the `profile` target in `CMakeLists.txt`:
   ```cmake
   add_custom_target(profile
       COMMAND perf record ... ./2ECVRP ${CMAKE_SOURCE_DIR}/instances/your/instance/file.dat
       ...
   )
   ```

2. To adjust profiling parameters:
   - `-F 99`: Sampling frequency (Hz)
   - `-g`: Enable call-graph recording
   - `--call-graph dwarf`: Use DWARF debug info for accurate call graphs

## Troubleshooting

1. If you see permission errors:
   ```bash
   sudo sysctl -w kernel.perf_event_paranoid=1
   ```

2. If symbols are not resolved:
   - Ensure you're using the RelWithDebInfo build preset
   - Check if debug symbols are present: `file out/build/profile/2ECVRP`

3. For kernel symbol resolution issues:
   ```bash
   sudo sysctl -w kernel.kptr_restrict=0
