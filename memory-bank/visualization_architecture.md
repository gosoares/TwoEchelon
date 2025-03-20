# Visualization Architecture

## Design Overview
**2024-03-20 10:55:00** - Enhanced architecture documentation for crash recovery

```mermaid
graph TD
    A[Data Loader] --> B[Parser]
    B --> C[Raw Data Model]
    C --> D[Visualization Engine]
    D --> E[Plotly Base Renderer]
    D --> F[Extension Hooks]
    E --> G[Echelon Styling]
    E --> H[Interactive Features]
    E --> I[Coordinate Preservation]
```

## Key Design Decisions
1. **Coordinate Handling**
   - Raw coordinates preserved exactly from input files
   - No normalization to maintain C++ solver compatibility
   - Direct mapping: 1 unit = 1 pixel in visualization

2. **Styling Convention**
   ```python
   STYLE_RULES = {
       'first_echelon': {'color': '#ff0000', 'width': 3},
       'second_echelon': {'color': '#0000ff', 'width': 1},
       'depot': {'symbol': 'star', 'size': 15},
       'satellite': {'symbol': 'square', 'size': 12},
       'customer': {'symbol': 'circle', 'size_scale': 0.1}  # Size relative to demand
   }
   ```

## Implementation Blueprint
### 1. Data Parsing
- **Instance File (.dat) Structure**
  ```python
  def parse_dat(path: str) -> Tuple[Dict, Dict, List]:
      """
      Returns: 
      - vehicle_specs: {'trucks': [...], 'city_freighters': [...]}
      - locations: {'depot': (x,y), 'satellites': [(x,y), ...]}
      - customers: [(x, y, demand), ...]
      """
  
  # Example .dat line formats:
  # Trucks: "3,15000,1,0" → 3 trucks, 15k capacity
  # Customers: "151,264,1100" → x=151, y=264, demand=1100
  ```

- **Solution File (.sol) Structure**
  ```python
  def parse_sol(path: str) -> Dict[str, List]:
      """
      Returns:
      - {'first_echelon': [VehicleRoute], 'second_echelon': [VehicleRoute]}
      """
  
  # Example .sol format:
  # FEROUTES 2 → 2 first-echelon routes
  # 1 10 12 15 13 6 5 → Vehicle 1 route
  ```

### 2. Visualization Engine
- **Core Rendering Flow**
  ```python
  class PlotlyRenderer:
      def __init__(self, solution: TwoEchelonSolution):
          self.fig = go.Figure()
          
      def _add_base_layer(self):
          # Plot depot/satellites with star/square markers
          
      def _add_routes(self):
          # First echelon: thick red lines
          # Second echelon: thin blue lines
          
      def _add_hover(self):
          # Customdata: [id, type, demand]
  ```

### 3. Extension System
- **Hook Registration Example**
  ```python
  @VizExtensions.register_overlay('demand_heatmap')
  def add_demand_heatmap(fig, solution):
      # Add a heatmap layer showing demand density
      return fig
  ```

## Key Implementation Decisions
1. **Node Indexing**
   - Consistent with C++ solver implementation
   - Depot is always node 0
   - Satellites start from node 1
   - Customers follow satellites sequentially

2. **Coordinate System**
   - Raw coordinates preserved exactly as in input files
   - No normalization applied
   - Automatic scaling handled by Plotly's layout system

3. **Extension Support**
   - Modular class structure
   - Style dictionary for easy customization
   - Hook system for future overlays


## Recovery Context
- **Critical Dependencies**
  ```
  plotly>=5.0.0
  pandas>=1.3.0
  ```

- **Test Strategy**
  - Visual validation with sample Set2a instances
  - Automated checks for:
    - File parsing completeness
    - Route count matching
    - Coordinate accuracy

## Future Extension Points
1. Pyvis integration for network diagrams
2. Solution comparison view (side-by-side)
3. Algorithm animation framework
4. Performance dashboard (route utilization stats)

## Node Indexing Pattern
Following the C++ codebase convention:
- **depot**: vertex 0
- **satellites**: vertices 1 to nb_satellites
- **customers**: vertices (nb_satellites+1) to (nb_satellites+nb_customers)

This indexing is preserved across both echelons to maintain consistency with the solver implementation.

## Design Overview
**2024-03-20 10:55:00** - Enhanced architecture documentation for crash recovery
**2024-03-20 11:00:00** - Implementation details and decisions added

```mermaid
graph TD
    A[Data Loader] --> B[Parser]
    B --> C[Raw Data Model]
    C --> D[Visualization Engine]
    D --> E[Plotly Base Renderer]
    D --> F[Extension Hooks]
    E --> G[Echelon Styling]
    E --> H[Interactive Features]
    E --> I[Coordinate Preservation]
```

## Implementation Details

### 1. Package Structure
```
scripts/visualization/
├── __init__.py         # Package exports and documentation
├── dataclasses.py      # Core data models
├── data_loader.py      # File parsing
├── plotly_viz.py       # Visualization engine
└── example.py          # Usage example
```

### 2. Data Models
```python
@dataclass
class VehicleSpecs:
    count: int
    capacity: int
    cost_per_distance: float
    fixed_cost: float

@dataclass
class VehicleRoute:
    vehicle_id: int
    nodes: List[int]

@dataclass
class TwoEchelonSolution:
    trucks: VehicleSpecs
    city_freighters: VehicleSpecs
    depot: Tuple[float, float]
    satellites: Dict[int, Tuple[float, float]]
    customers: Dict[int, Tuple[float, float, float]]
    first_echelon: List[VehicleRoute]
    second_echelon: List[VehicleRoute]
```

### 3. Instance File (.dat) Structure
```
!Trucks: (total #, capacity, cost per distance, fixcost)
3,15000,1,0
!CityFreighters: (max cf/sat, total #, cap, cost/dist, fixcost)
4,4,6000,1,0
!Stores: (first: depot x,y; then: satellites x,y)
145,215 146,246 147,193
!Customers: (x,y,demand)
151,264,1100 159,261,700 130,254,800
```

### 4. Solution File (.sol) Structure
```
TIME 648
COST 417.06930430731546
FEROUTES 2
1 10 12 15 13 6 5
2 20 17 14 16 18
SEROUTES 4
1 10 12 15 13 6 5
1 11 9 7 4 3 8
2 20 17 14 16 18
2 21 23 22 19
```

### 5. Visualization Features
- **Style Constants:**
  ```python
  STYLE = {
      'first_echelon': {'color': '#ff0000', 'width': 3},
      'second_echelon': {'color': '#0000ff', 'width': 1},
      'depot': {'symbol': 'star', 'size': 15, 'color': '#000000'},
      'satellite': {'symbol': 'square', 'size': 12, 'color': '#ff8c00'},
      'customer': {'symbol': 'circle', 'size': 8, 'color': '#4169e1'}
  }
  ```

- **Interactive Elements:**
  - Hover information for nodes (ID, type, demand)
  - Route visibility toggles via legend
  - Zoom and pan capabilities
  - Customer marker size scaled by demand

### 6. Usage Example
```python
from visualization.data_loader import load_solution
from visualization.plotly_viz import PlotlyRenderer

# Load solution
solution = load_solution("instance.dat", "solution.sol")

# Create visualization
renderer = PlotlyRenderer(solution)
fig = renderer.render()

# Save HTML file
fig.write_html("visualization.html")
```

## Key Implementation Decisions
1. **Coordinate System**
   - Raw coordinates preserved exactly as in input files
   - No normalization to maintain compatibility with solver
   - Direct pixel mapping in visualization

2. **Data Organization**
   - Node IDs maintained as integers
   - Dictionary-based storage for O(1) lookups
   - Consistent indexing across both echelons

3. **Extension System**
   - Decorator-based overlay registration
   - Direct access to Plotly figure object
   - Independent styling per overlay

## Dependencies
```
plotly>=5.0.0
```

## Recovery Context
To resume development:
1. Check package structure in scripts/visualization/
2. Review docstrings for usage examples
3. See example.py for complete workflow

## Future Development
1. Performance optimizations if needed for larger datasets
2. Additional overlay implementations
3. Animation support for solution construction
4. Comparative visualization features


## Latest Updates
**2024-03-20 10:55:00** - Enhanced architecture documentation for crash recovery
**2024-03-20 11:00:00** - Implementation details and decisions added
**2024-03-20 11:11:00** - Virtual environment setup added
**2024-03-20 11:19:00** - Updated node indexing to match C++ codebase
**2024-03-20 11:27:00** - Fixed route interpretation and layer ordering
**2024-03-20 11:30:00** - Added distance calculations and enhanced visualization details

## Enhanced Visualization Features
1. **Route Information**
   - Distance calculations for each route
   - Complete sequence display in legend
   - Color coding (red for first echelon, blue for second echelon)

2. **Interactive Elements**
   - Detailed hover information for nodes
   - Route visibility toggles in legend
   - Zoom and pan capabilities
   - Customer marker size scaled by demand

3. **Layout Improvements**
   - Main title with route color legend
   - Route distances in legend entries
   - Sequence information for each route
   - Optimal marker layering for overlapping nodes

## Node Indexing Pattern
Following the C++ codebase convention:
- **depot**: vertex 0
- **satellites**: vertices 1 to nb_satellites
- **customers**: vertices (nb_satellites+1) to (nb_satellites+nb_customers)

## Solution File Structure
### First Echelon Routes (FEROUTES)
- Each route represents depot -> satellite -> depot movement
- Line format: single number representing the satellite ID
- Example:
  ```
  FEROUTES 2
  1    # Route: depot -> satellite 1 -> depot
  2    # Route: depot -> satellite 2 -> depot
  ```

### Second Echelon Routes (SEROUTES)
- First number is the satellite ID where route starts and ends
- Remaining numbers are customer IDs visited in sequence
- Example:
  ```
  SEROUTES 4
  1 10 12 15  # Route: satellite 1 -> customers [10,12,15] -> satellite 1
  2 20 17 14  # Route: satellite 2 -> customers [20,17,14] -> satellite 2
  ```

## Visualization Layer Order
To handle overlapping nodes (customers at same location as satellites):
1. Customer markers (bottom layer)
2. First echelon routes
3. Second echelon routes
4. Depot marker
5. Satellite markers (top layer)

## Implementation Details

### 1. Package Structure
```
scripts/visualization/
├── __init__.py         # Package exports and documentation
├── models.py           # Core data models
├── data_loader.py      # File parsing
├── plotly_viz.py       # Visualization engine
├── example.py          # Usage example
├── test_visualization.py # Test script
└── requirements.txt    # Package dependencies
```

### 2. Distance Calculation
```python
def _calculate_distance(self, point1: Tuple[float, float], 
                       point2: Tuple[float, float]) -> float:
    """Calculate Euclidean distance between two points."""
    return math.sqrt((point2[0] - point1[0])**2 + 
                    (point2[1] - point1[1])**2)

def _calculate_route_distance(self, points: List[Tuple[float, float]]) -> float:
    """Calculate total distance of a route."""
    total = 0
    for i in range(len(points) - 1):
        total += self._calculate_distance(points[i], points[i + 1])
    return total
```

### 3. Legend Format
```python
# First Echelon Route
f'{name}<br><sup>Satellite {satellite} (dist: {distance:.1f})</sup>'

# Second Echelon Route
sequence = f"Sat {satellite_id} → " + " → ".join(customer_sequence)
f'{name}<br><sup>{sequence}</sup><br><sup>Distance: {distance:.1f}</sup>'
```

### 4. Style Configuration
```python
STYLE = {
    'first_echelon': {'color': '#ff0000', 'width': 3},
    'second_echelon': {'color': '#0000ff', 'width': 1},
    'depot': {'symbol': 'star', 'size': 15, 'color': '#000000'},
    'satellite': {'symbol': 'square', 'size': 12, 'color': '#ff8c00'},
    'customer': {'symbol': 'circle', 'size': 8, 'color': '#4169e1'}
}
```

## Usage Example
```python
from visualization.data_loader import load_solution
from visualization.plotly_viz import PlotlyRenderer

# Load solution
solution = load_solution("instance.dat", "solution.sol")

# Create visualization
renderer = PlotlyRenderer(solution)
fig = renderer.render()

# Save HTML file with CDN resources
fig.write_html(
    "visualization.html",
    include_plotlyjs='cdn',
    full_html=True
)
```

## Key Implementation Decisions
1. **Node Indexing**
   - Consistent with C++ solver implementation
   - Vertex IDs match solver's internal representation
   - Direct mapping for all node types

2. **Route Visualization**
   - Clear distinction between echelons
   - Complete route information in legend
   - Distance calculations for analysis

3. **Layer Management**
   - Optimized for overlapping nodes
   - Clear visual hierarchy
   - Interactive legends for route control

4. **Performance**
   - CDN-based plotly.js loading
   - Efficient coordinate mapping
   - Minimal route recalculation

## Recovery Context
To resume development:
1. Ensure virtual environment is activated:
   ```bash
   source scripts/visualization/.venv/bin/activate
   ```
2. Run test visualization:
   ```bash
   python scripts/visualization/test_visualization.py
   ```
3. Check output in out/visualization/ directory

## Future Development
1. Add solution comparison visualization
2. Implement move operation animations
3. Add performance metrics dashboard
4. Support for large-scale instances (>100 nodes)
5. Add total solution cost calculations
6. Implement route optimization statistics

# 2ECVRP Visualization Tool Documentation

## Latest Features
**2024-03-20**
- Curved paths for shared edges in first echelon routes
- Instance name shown in Set/Name format
- Solution cost and execution time in title
- Chrome browser rendering
- Improved route visibility with proper layering

## Command-Line Usage
```bash
# Basic usage
python scripts/visualization/visualize_solution.py <solution_file>

# Examples for different instance sets
python scripts/visualization/visualize_solution.py out/params3/Set2a/E-n22-k4-s6-17_0.sol
python scripts/visualization/visualize_solution.py out/params3/Set3/E-n51-k5-s41-44_4.sol
python scripts/visualization/visualize_solution.py out/last/Set5/100-5-1_0.sol
```

## Features

### 1. Route Visualization
- **First Echelon Routes (Red)**
  - Curved paths when multiple routes share same edges
  - Always depot → satellites → depot pattern
  - Route information shows satellites visited and distance

- **Second Echelon Routes (Blue)**
  - Satellite → customers → satellite pattern
  - Complete sequence shown in legend
  - Route distance included

### 2. Node Types
- **Depot**: Black star (⭐)
- **Satellites**: Orange squares (■)
- **Customers**: Blue circles (●) sized by demand

### 3. Interactive Elements
- Hover information for all nodes
- Route visibility toggles in legend
- Pan and zoom capabilities
- Route sequence and distance in legend

## File Structure
```
scripts/visualization/
├── __init__.py         # Package initialization
├── models.py          # Data structures
├── data_loader.py     # File parsing
├── plotly_viz.py      # Visualization engine
├── visualize_solution.py # CLI interface
└── requirements.txt   # Dependencies
```

## Implementation Details

### 1. Node Indexing
Following C++ codebase convention:
- **depot**: vertex 0
- **satellites**: vertices 1 to nb_satellites
- **customers**: vertices (nb_satellites+1) to (nb_satellites+nb_customers)

### 2. Data Loading
```python
# Load solution data
solution, cost, time = load_solution(dat_file, sol_file)

# Create visualization
renderer = PlotlyRenderer(solution)
fig = renderer.render(
    instance_name=f"{set_name}/{instance_name}",
    cost=cost,
    time=time
)
```

### 3. Curved Path Generation
```python
def _get_curve_points(self, start, end, curve_number, total_curves):
    """Generate curved path for shared edges."""
    # Base intensity is 20% of edge length
    base_intensity = length * 0.2
    # Each route gets different curve intensity
    relative_position = (curve_number + 1) / (total_curves + 1)
    curve_intensity = base_intensity * relative_position
```

### 4. Browser Integration
```python
def open_in_chrome(file_path: str):
    """Open visualization in Chrome browser."""
    chrome_paths = {
        "Linux": [
            "/usr/bin/google-chrome",
            "/usr/bin/google-chrome-stable",
            "/usr/bin/chromium-browser"
        ],
        "Darwin": [  # macOS
            "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
        ],
        "Windows": [
            r"C:\Program Files\Google\Chrome\Application\chrome.exe",
            r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe"
        ]
    }
```

## Visualization Output
1. **Title Section**
   ```
   2ECVRP Solution - Set3/E-n51-k5-s41-44
   Cost: 809.97 | Time: 12926.00s
   Red: First Echelon Routes | Blue: Second Echelon Routes
   ```

2. **Route Legend**
   ```
   First Echelon Route 1
   Satellites: 2, 1 | Distance: 145.2
   
   Second Echelon Route 1
   Sat 1 → 95 → 97 → Sat 1 | Distance: 82.3
   ```

## Key Implementation Decisions
1. **Layer Ordering**
   - Customers markers (bottom)
   - First echelon routes
   - Second echelon routes
   - Depot marker
   - Satellite markers (top)

2. **Route Differentiation**
   - Shared edges drawn as curves
   - Different curve intensities for parallel routes
   - Straight lines for unique edges

3. **Performance**
   - CDN-based plotly.js loading
   - Efficient curve point generation
   - Smart legend placement

## Usage Examples
1. **Basic Visualization**
   ```bash
   python visualize_solution.py out/params3/Set2a/E-n22-k4-s6-17_0.sol
   ```

2. **Large Instance**
   ```bash
   python visualize_solution.py out/last/Set5/100-5-1_0.sol
   ```

## Output Directory Structure
```
out/
└── visualization/
    ├── E-n22-k4-s6-17_0.html
    ├── E-n51-k5-s41-44_4.html
    └── 100-5-1_0.html
```

## Dependencies
```
plotly>=5.0.0
```

## Recovery Context
To resume development:
1. Ensure virtual environment is activated:
   ```bash
   source scripts/visualization/.venv/bin/activate
   ```
2. Install dependencies:
   ```bash
   pip install -r scripts/visualization/requirements.txt
   ```
3. Run visualization:
   ```bash
   python visualize_solution.py <solution_file>

