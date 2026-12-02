#pragma once

#include <string>
#include <vector>
#include <memory>
#include <random>

enum class WorkloadClass {
    LATENCY_CRITICAL = 0,
    IO_INTENSIVE = 1,
    COMPUTE_INTENSIVE = 2,
    BATCH = 3
};

inline std::string workload_class_to_string(WorkloadClass c) {
    switch (c) {
        case WorkloadClass::LATENCY_CRITICAL: return "LATENCY_CRITICAL";
        case WorkloadClass::IO_INTENSIVE:     return "IO_INTENSIVE";
        case WorkloadClass::COMPUTE_INTENSIVE:return "COMPUTE_INTENSIVE";
        case WorkloadClass::BATCH:            return "BATCH";
    }
    return "UNKNOWN";
}

enum class PhaseType {
    CPU,
    DISK_IO
};

struct Phase {
    PhaseType type;
    double duration_ms; // Duration for CPU, or transfer base time for I/O
    double io_size_kb;  // Size of I/O request in KB (if type == DISK_IO)
    bool is_write;      // Read vs Write
};

struct Task {
    int id;
    std::string name;
    WorkloadClass true_class;
    WorkloadClass predicted_class;
    
    double arrival_time_ms;
    double deadline_ms; // 0 if no strict deadline
    
    std::vector<Phase> phases;
    size_t current_phase_idx = 0;
    double remaining_phase_duration = 0.0;
    
    // Runtime execution metrics
    double start_time_ms = -1.0;
    double finish_time_ms = -1.0;
    double total_cpu_time_ms = 0.0;
    double total_io_time_ms = 0.0;
    double cpu_wait_time_ms = 0.0;
    double io_wait_time_ms = 0.0;
    
    int voluntary_switches = 0;
    int involuntary_preemptions = 0;
    double last_ready_enqueue_time = 0.0;
    double last_io_enqueue_time = 0.0;
    
    // Scheduler-specific metadata
    double vruntime = 0.0;         // For CFS
    double dynamic_priority = 0.0; // For WACDS
    int io_credits = 0;            // For WACDS storage budget
    bool io_unblock_boost = false;  // Boost after finishing I/O
    
    bool is_finished() const {
        return current_phase_idx >= phases.size();
    }
    
    double response_time() const {
        return (start_time_ms >= 0) ? (start_time_ms - arrival_time_ms) : 0.0;
    }
    
    double turnaround_time() const {
        return (finish_time_ms >= 0) ? (finish_time_ms - arrival_time_ms) : 0.0;
    }
    
    bool is_deadline_missed() const {
        if (deadline_ms <= 0.0 || finish_time_ms < 0.0) return false;
        return finish_time_ms > deadline_ms;
    }
};

class TraceGenerator {
public:
    TraceGenerator(unsigned int seed = 42);
    
    // Generates a trace with heterogeneous data center workloads
    std::vector<std::shared_ptr<Task>> generate_workload_trace(
        int num_tasks, 
        double arrival_rate_lambda, // Tasks arriving per second
        double lc_ratio = 0.35,     // 35% Latency-Critical microservices
        double io_ratio = 0.25,     // 25% I/O-intensive OLTP
        double cpu_ratio = 0.20,    // 20% Compute-intensive
        double batch_ratio = 0.20   // 20% Batch processing
    );

private:
    std::mt19937 rng_;
    
    std::shared_ptr<Task> create_latency_critical_task(int id, double arrival_time);
    std::shared_ptr<Task> create_io_intensive_task(int id, double arrival_time);
    std::shared_ptr<Task> create_compute_intensive_task(int id, double arrival_time);
    std::shared_ptr<Task> create_batch_task(int id, double arrival_time);
};
