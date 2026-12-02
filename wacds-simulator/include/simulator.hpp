#pragma once

#include "workload.hpp"
#include "event.hpp"
#include "baseline_scheduler.hpp"
#include "wacds_scheduler.hpp"

#include <queue>
#include <vector>
#include <memory>
#include <string>

enum class SchedulerType {
    BASELINE_CFS_DEADLINE,
    WACDS_COORDINATED
};

inline std::string scheduler_type_to_string(SchedulerType t) {
    switch (t) {
        case SchedulerType::BASELINE_CFS_DEADLINE: return "Baseline_CFS_Deadline";
        case SchedulerType::WACDS_COORDINATED:     return "WACDS_Coordinated";
    }
    return "UNKNOWN";
}

struct SimulationMetrics {
    std::string scheduler_name;
    int total_tasks = 0;
    int completed_tasks = 0;
    double makespan_ms = 0.0;
    
    // Response Times (Time to First Execution)
    double avg_response_time_ms = 0.0;
    double p50_response_time_ms = 0.0;
    double p95_response_time_ms = 0.0;
    double p99_response_time_ms = 0.0;
    
    // End-to-End Turnaround Times (Job Completion Latency)
    double avg_turnaround_time_ms = 0.0;
    double p50_turnaround_time_ms = 0.0;
    double p95_turnaround_time_ms = 0.0;
    double p99_turnaround_time_ms = 0.0;
    
    double avg_cpu_wait_time_ms = 0.0;
    double avg_io_wait_time_ms = 0.0;
    
    // Per-Class Breakdown
    double lc_avg_turnaround_ms = 0.0;
    double lc_p99_turnaround_ms = 0.0;
    double io_avg_turnaround_ms = 0.0;
    double cpu_avg_turnaround_ms = 0.0;
    double batch_avg_turnaround_ms = 0.0;
    
    // Utilization & Overhead
    double cpu_utilization_pct = 0.0;
    double disk_utilization_pct = 0.0;
    int total_context_switches = 0;
    
    // SLA
    int deadline_misses = 0;
    double deadline_miss_rate_pct = 0.0;
};

struct TimeSeriesSample {
    double timestamp_ms;
    double cpu_utilization;
    double disk_utilization;
    int cpu_queue_depth;
    int disk_queue_depth;
};

class Simulator {
public:
    Simulator(
        SchedulerType type, 
        int num_cpu_cores = 4, 
        double disk_bandwidth_kb_per_ms = 500.0 // 500 MB/s
    );

    void load_tasks(const std::vector<std::shared_ptr<Task>>& tasks);
    SimulationMetrics run();

    const std::vector<TimeSeriesSample>& get_time_series() const { return time_series_; }
    const std::vector<std::shared_ptr<Task>>& get_completed_tasks() const { return completed_tasks_; }

private:
    SchedulerType type_;
    int num_cores_;
    double disk_bandwidth_;
    
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> event_queue_;
    
    std::unique_ptr<BaselineScheduler> baseline_sched_;
    std::unique_ptr<WACDSScheduler> wacds_sched_;
    
    // Hardware states
    std::vector<std::shared_ptr<Task>> core_running_tasks_;
    std::vector<double> core_slice_start_time_;
    std::vector<double> core_scheduled_end_time_;
    std::shared_ptr<Task> active_disk_task_ = nullptr;
    
    double current_time_ms_ = 0.0;
    double total_busy_cpu_time_ms_ = 0.0;
    double total_busy_disk_time_ms_ = 0.0;
    int total_context_switches_ = 0;
    
    std::vector<std::shared_ptr<Task>> completed_tasks_;
    std::vector<TimeSeriesSample> time_series_;
    
    // Internal event handlers
    void handle_task_arrival(const Event& ev);
    void handle_cpu_quantum_expired(const Event& ev);
    void handle_cpu_phase_completed(const Event& ev);
    void handle_disk_io_completed(const Event& ev);
    void handle_periodic_tick(const Event& ev);
    
    void try_schedule_cpus();
    void try_schedule_disk();
    void check_and_apply_preemption();
    
    double calculate_io_duration(const Phase& phase);
    void record_telemetry_sample();
    SimulationMetrics compute_metrics();
};
