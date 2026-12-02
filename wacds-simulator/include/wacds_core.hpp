#pragma once

#include <string>
#include <vector>
#include <memory>
#include <iostream>
#include <cmath>
#include <algorithm>

// Storage Device Type
enum class StorageType {
    TRADITIONAL_HDD,
    MODERN_SSD
};

inline std::string storage_type_to_string(StorageType s) {
    return (s == StorageType::TRADITIONAL_HDD) ? "Traditional HDD" : "Modern SSD";
}

// Workload Classification Types
enum class WorkloadCategory {
    CPU_INTENSIVE,
    IO_INTENSIVE,
    INTERACTIVE,
    MIXED
};

inline std::string workload_category_to_string(WorkloadCategory w) {
    switch (w) {
        case WorkloadCategory::CPU_INTENSIVE: return "CPU-Intensive";
        case WorkloadCategory::IO_INTENSIVE:  return "I/O-Intensive";
        case WorkloadCategory::INTERACTIVE:   return "Interactive";
        case WorkloadCategory::MIXED:         return "Mixed";
    }
    return "Unknown";
}

// Algorithm Selection
enum class CpuAlgorithm {
    ROUND_ROBIN,
    SHORTEST_JOB_FIRST,
    PRIORITY_SCHEDULING,
    ADAPTIVE_HYBRID
};

inline std::string cpu_algorithm_to_string(CpuAlgorithm a) {
    switch (a) {
        case CpuAlgorithm::ROUND_ROBIN:        return "Round Robin (RR)";
        case CpuAlgorithm::SHORTEST_JOB_FIRST: return "Shortest Job First (SJF)";
        case CpuAlgorithm::PRIORITY_SCHEDULING:return "Priority Scheduling";
        case CpuAlgorithm::ADAPTIVE_HYBRID:    return "Adaptive Hybrid / Multi-Queue";
    }
    return "Unknown";
}

enum class DiskAlgorithm {
    FCFS,
    SSTF,
    SCAN,
    SSD_TAGGED_DISPATCH
};

inline std::string disk_algorithm_to_string(DiskAlgorithm a) {
    switch (a) {
        case DiskAlgorithm::FCFS:                return "FCFS (First-Come, First-Served)";
        case DiskAlgorithm::SSTF:                return "SSTF (Shortest Seek Time First)";
        case DiskAlgorithm::SCAN:                return "SCAN (Elevator Algorithm)";
        case DiskAlgorithm::SSD_TAGGED_DISPATCH: return "SSD Tagged Direct Dispatch";
    }
    return "Unknown";
}

// Process State in Step 5 Coordination
enum class ProcessState {
    NOT_ARRIVED,
    READY_CPU,
    RUNNING_CPU,
    WAITING_DISK_IO,
    TERMINATED
};

// Process Definition for 7-step Framework
struct FrameworkProcess {
    int pid;
    std::string name;
    double arrival_time_ms;
    double cpu_burst_ms;
    double remaining_cpu_ms;
    int priority;           // 1 (Highest) to 5 (Lowest)
    bool has_disk_io;
    int disk_track;         // Track/Cylinder on HDD (0 - 199) or Block on SSD
    double disk_io_ms;      // Base I/O transfer time
    double remaining_io_ms;
    bool is_interactive;

    // Coordination state
    ProcessState state = ProcessState::NOT_ARRIVED;
    double start_time_ms = -1.0;
    double finish_time_ms = -1.0;
    double waiting_time_ms = 0.0;
    double response_time_ms = -1.0;
    double turnaround_time_ms = 0.0;
    double disk_wait_time_ms = 0.0;
};

// Execution Gantt Entry for Step 5 / Step 6
struct GanttSlice {
    std::string resource; // "CPU" or "DISK"
    int pid;
    std::string process_name;
    double start_time;
    double end_time;
    int track = -1;
};

// Step 2 & 3 Analysis Result
struct AnalysisResult {
    WorkloadCategory detected_workload;
    double avg_cpu_burst_ms;
    double io_ratio;
    double interactive_ratio;
    
    CpuAlgorithm selected_cpu_algo;
    std::string cpu_selection_reason;
    
    DiskAlgorithm selected_disk_algo;
    std::string disk_selection_reason;
    
    double dynamic_quantum_ms = 4.0;
};

// Step 6 Performance Summary
struct FrameworkPerformance {
    std::string framework_mode; // "Traditional (Static)" vs "Workload-Aware"
    int total_processes = 0;
    double avg_waiting_time_ms = 0.0;
    double avg_response_time_ms = 0.0;
    double avg_turnaround_time_ms = 0.0;
    double cpu_utilization_pct = 0.0;
    double disk_throughput_ops_per_sec = 0.0;
    double total_makespan_ms = 0.0;
    double total_head_movement_tracks = 0.0; // For HDD
};
