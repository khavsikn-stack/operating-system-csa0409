#pragma once

#include "workload.hpp"
#include <deque>
#include <vector>
#include <memory>

class BaselineScheduler {
public:
    BaselineScheduler(int num_cpu_cores = 4, double quantum_ms = 4.0);
    
    // CPU management
    void enqueue_cpu(std::shared_ptr<Task> task, double current_time_ms);
    std::shared_ptr<Task> schedule_cpu(int core_id, double current_time_ms);
    double get_quantum(std::shared_ptr<Task> task) const;
    bool has_cpu_ready_tasks() const;
    size_t cpu_queue_size() const;

    // Disk I/O management (standard FIFO / mq-deadline)
    void enqueue_disk(std::shared_ptr<Task> task, double current_time_ms);
    std::shared_ptr<Task> schedule_disk(double current_time_ms);
    bool has_disk_requests() const;
    size_t disk_queue_size() const;

    void update_task_vruntime(std::shared_ptr<Task> task, double execution_time_ms);

private:
    int num_cores_;
    double base_quantum_ms_;
    
    // Standard CFS ready queue sorted by vruntime
    std::vector<std::shared_ptr<Task>> cpu_ready_queue_;
    
    // Standard FIFO disk queue
    std::deque<std::shared_ptr<Task>> disk_queue_;
    
    double min_vruntime_ = 0.0;
};
