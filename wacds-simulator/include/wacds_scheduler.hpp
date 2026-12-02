#pragma once

#include "workload.hpp"
#include <deque>
#include <vector>
#include <memory>
#include <map>

class WACDSScheduler {
public:
    WACDSScheduler(int num_cpu_cores = 4, double base_quantum_ms = 4.0);

    // CPU management
    void enqueue_cpu(std::shared_ptr<Task> task, double current_time_ms);
    std::shared_ptr<Task> schedule_cpu(int core_id, double current_time_ms);
    double get_quantum(std::shared_ptr<Task> task) const;
    bool has_cpu_ready_tasks() const;
    size_t cpu_queue_size() const;

    // Disk I/O management
    void enqueue_disk(std::shared_ptr<Task> task, double current_time_ms);
    std::shared_ptr<Task> schedule_disk(double current_time_ms);
    bool has_disk_requests() const;
    size_t disk_queue_size() const;

    // Cross-layer telemetry & feedback
    void on_cpu_phase_finished(std::shared_ptr<Task> task, double burst_duration_ms);
    void on_disk_io_finished(std::shared_ptr<Task> task, double io_duration_ms);
    void periodic_profiler_tick(double current_time_ms);

    // Telemetry getters
    double get_disk_congestion_level() const;
    int get_classified_count(WorkloadClass c) const;

private:
    int num_cores_;
    double base_quantum_ms_;

    // Multi-tier CPU ready queues
    std::deque<std::shared_ptr<Task>> cpu_queue_lc_;    // Tier 0: Latency-Critical & Boosted
    std::deque<std::shared_ptr<Task>> cpu_queue_io_;    // Tier 1: I/O-Intensive
    std::deque<std::shared_ptr<Task>> cpu_queue_cpu_;   // Tier 2: Compute-Intensive
    std::deque<std::shared_ptr<Task>> cpu_queue_batch_; // Tier 3: Batch / Best-effort

    // Weighted Disk queues
    std::deque<std::shared_ptr<Task>> disk_queue_lc_;
    std::deque<std::shared_ptr<Task>> disk_queue_io_;
    std::deque<std::shared_ptr<Task>> disk_queue_cpu_;
    std::deque<std::shared_ptr<Task>> disk_queue_batch_;

    // Credit budget allocations per epoch
    int credit_lc_ = 10;
    int credit_io_ = 6;
    int credit_cpu_ = 3;
    int credit_batch_ = 1;

    int current_credits_lc_ = 10;
    int current_credits_io_ = 6;
    int current_credits_cpu_ = 3;
    int current_credits_batch_ = 1;

    // Congestion threshold
    size_t disk_congestion_threshold_ = 8;
    bool is_storage_congested_ = false;

    // Online classification helper
    void update_task_classification(std::shared_ptr<Task> task);
    void refill_disk_credits();
};
