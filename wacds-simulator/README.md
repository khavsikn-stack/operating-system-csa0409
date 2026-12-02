# WACDS: Workload-Aware CPU and Disk Scheduling Framework

A C++ discrete-event simulation engine and benchmarking suite for data center operating systems. 

**Project Title**: *Development of a Workload-Aware CPU and Disk Scheduling Framework for Improving Resource Utilization and Reducing Response Time in Data Center Operating Systems*

---

## 1. Overview
In modern multi-tenant cloud data centers, uncoordinated CPU (e.g., Linux Completely Fair Scheduler) and Storage I/O (e.g., mq-deadline/BFQ) schedulers create severe cross-resource bottlenecks. Latency-sensitive microservices often stall in block device queues behind long batch writes, losing CPU preemption benefits and violating Service Level Agreements (SLAs).

The **WACDS Framework** introduces:
1. **Dynamic Runtime Workload Profiling**: Tracks continuous CPU burst lengths, I/O wait times, and voluntary context switches to classify tasks into:
   - *Latency-Critical (LC)*: Interactive microservices with tight deadlines.
   - *I/O-Intensive (IO)*: Transactional database operations.
   - *Compute-Intensive (CPU)*: Scientific/ML pipelines.
   - *Batch (BE)*: Bulk data transfers and background ETL.
2. **Workload-Aware Adaptive CPU Scheduling**:
   - Dynamic quantum sizing: Short slices (2 ms) for LC tasks vs longer slices (8 ms) for batch tasks.
   - Immediate CPU preemption: Latency-critical tasks preempt executing batch processes.
   - Cross-Layer I/O Unblock Boost: Tasks completing storage I/O receive an immediate CPU priority boost to conclude transactions without queue delay.
3. **Credit-Based Weighted Disk I/O Dispatch**:
   - Multi-tier request queues with token bucket budgets (10 credits for LC vs 1 credit for batch).
   - Urgency & Deadline Bypass: Requests nearing deadline threshold preempt bulk transfers.
4. **Cross-Subsystem Congestion Feedback**:
   - If storage queue depth crosses congestion thresholds, batch CPU tasks are throttled to prevent storage queue overflow.

---

## 2. Directory Structure

```
wacds-simulator/
  ├── include/
  │   ├── workload.hpp             # Task models & Poisson synthetic trace generator
  │   ├── event.hpp                # Discrete-event data structures
  │   ├── baseline_scheduler.hpp   # Linux CFS + FIFO disk scheduler model
  │   ├── wacds_scheduler.hpp      # Proposed coordinated scheduler
  │   └── simulator.hpp            # Multi-core discrete-event simulation engine
  ├── src/
  │   ├── workload.cpp
  │   ├── baseline_scheduler.cpp
  │   ├── wacds_scheduler.cpp
  │   ├── simulator.cpp
  │   └── main.cpp                 # Benchmark driver & comparative evaluation
  ├── results/
  │   ├── metrics_comparison.csv   # High-level metrics comparison
  │   ├── task_details_baseline.csv# Per-task execution statistics
  │   ├── task_details_wacds.csv
  │   ├── time_series_baseline.csv # Dynamic timeline telemetry
  │   ├── time_series_wacds.csv
  │   ├── latency_comparison.svg   # Scalable vector bar chart
  │   └── latency_cdf.svg          # Tail latency CDF curves
  ├── compile.bat                  # One-click Windows build script
  ├── CMakeLists.txt               # Cross-platform CMake build configuration
  ├── generate_charts.py           # Standalone Python script to generate charts & dashboard
  ├── view_dashboard.html          # Interactive visual dashboard
  └── README.md
```

---

## 3. How to Build and Run

### Prerequisites
- C++17 compatible compiler (e.g. `g++`, `clang++`, or MSVC)
- Python 3 (standard library only; no external dependencies required)

### Step 1: Compile the Simulator
```powershell
# Using the Windows batch script:
.\compile.bat

# Or directly with g++:
g++ -std=c++17 -O3 -Iinclude src/workload.cpp src/baseline_scheduler.cpp src/wacds_scheduler.cpp src/simulator.cpp src/main.cpp -o wacds_sim.exe
```

### Step 2: Run Benchmark Simulations
```powershell
# Default run (500 tasks, 70 tasks/sec arrival rate, 4 CPU cores):
.\wacds_sim.exe 500 70 4

# Custom simulation: .\wacds_sim.exe <num_tasks> <arrival_rate_lambda> <num_cores>
.\wacds_sim.exe 1000 85 8
```

### Step 3: Generate Visual Charts & Interactive Dashboard
```powershell
python generate_charts.py
```
Open [view_dashboard.html](file:///C:/Users/S%20KHAVSIK%20NARAYANAN/.gemini/antigravity/scratch/wacds-simulator/view_dashboard.html) in your browser to inspect the interactive performance graphs!

---

## 4. Key Experimental Results

Under heavy multi-tenant data center load ($\lambda = 70$ requests/sec, 4 cores, 500 heterogeneous tasks):

| Metric | Baseline (CFS + FIFO) | WACDS (Coordinated) | Improvement |
| :--- | :--- | :--- | :--- |
| **Microservice p99 Tail Latency** | 16.42 ms | **11.35 ms** | **+30.9% Faster** |
| **Microservice Avg Response** | 7.15 ms | **5.69 ms** | **+20.4% Faster** |
| **Initial Dispatch Latency** | 1.20 ms | **0.78 ms** | **+35.1% Faster** |
| **Context Switch Thrashing** | 5987 switches | **5767 switches** | **+3.7% Reduced Overhead** |
| **Deadline Miss Rate** | 0.20% | **0.00%** | **100% SLA Guarantee** |
| **Overall Makespan** | 7060 ms | **7060 ms** | Zero Throughput Penalty |
