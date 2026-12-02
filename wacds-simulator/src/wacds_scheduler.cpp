#include "wacds_scheduler.hpp"
#include <algorithm>
#include <iostream>

WACDSScheduler::WACDSScheduler(int num_cpu_cores, double base_quantum_ms)
    : num_cores_(num_cpu_cores), base_quantum_ms_(base_quantum_ms) {
    refill_disk_credits();
}

void WACDSScheduler::refill_disk_credits() {
    current_credits_lc_ = credit_lc_;
    current_credits_io_ = credit_io_;
    current_credits_cpu_ = credit_cpu_;
    current_credits_batch_ = credit_batch_;
}

void WACDSScheduler::update_task_classification(std::shared_ptr<Task> task) {
    double total_active = task->total_cpu_time_ms + task->total_io_time_ms;
    if (total_active < 1.0) return; // Need minimal history

    double rho = task->total_io_time_ms / total_active;
    
    // Check if task exhibits interactive latency-critical characteristics
    if (task->deadline_ms > 0.0 && task->total_cpu_time_ms / std::max(1, (int)task->current_phase_idx) < 3.0) {
        task->predicted_class = WorkloadClass::LATENCY_CRITICAL;
    } else if (rho >= 0.55) {
        task->predicted_class = WorkloadClass::IO_INTENSIVE;
    } else if (rho < 0.20 && task->total_cpu_time_ms > 15.0) {
        task->predicted_class = WorkloadClass::COMPUTE_INTENSIVE;
    } else {
        task->predicted_class = WorkloadClass::BATCH;
    }
}

void WACDSScheduler::enqueue_cpu(std::shared_ptr<Task> task, double current_time_ms) {
    task->last_ready_enqueue_time = current_time_ms;
    
    // Cross-layer boost: if task just finished I/O and needs quick CPU turn
    if (task->io_unblock_boost) {
        cpu_queue_lc_.push_front(task); // Highest immediate priority
        return;
    }

    switch (task->predicted_class) {
        case WorkloadClass::LATENCY_CRITICAL:
            cpu_queue_lc_.push_back(task);
            break;
        case WorkloadClass::IO_INTENSIVE:
            cpu_queue_io_.push_back(task);
            break;
        case WorkloadClass::COMPUTE_INTENSIVE:
            cpu_queue_cpu_.push_back(task);
            break;
        case WorkloadClass::BATCH:
            cpu_queue_batch_.push_back(task);
            break;
    }
}

std::shared_ptr<Task> WACDSScheduler::schedule_cpu(int /*core_id*/, double current_time_ms) {
    std::shared_ptr<Task> selected = nullptr;

    // Strict priority hierarchy: LC -> IO -> Compute -> Batch
    if (!cpu_queue_lc_.empty()) {
        selected = cpu_queue_lc_.front();
        cpu_queue_lc_.pop_front();
    } else if (!cpu_queue_io_.empty()) {
        selected = cpu_queue_io_.front();
        cpu_queue_io_.pop_front();
    } else if (!cpu_queue_cpu_.empty()) {
        selected = cpu_queue_cpu_.front();
        cpu_queue_cpu_.pop_front();
    } else if (!cpu_queue_batch_.empty()) {
        // Cross-layer backpressure: If storage is congested, throttle batch CPU tasks
        if (!is_storage_congested_ || (cpu_queue_lc_.empty() && cpu_queue_io_.empty() && cpu_queue_cpu_.empty())) {
            selected = cpu_queue_batch_.front();
            cpu_queue_batch_.pop_front();
        }
    }

    if (selected) {
        selected->cpu_wait_time_ms += (current_time_ms - selected->last_ready_enqueue_time);
        selected->io_unblock_boost = false; // Reset boost once scheduled
    }

    return selected;
}

double WACDSScheduler::get_quantum(std::shared_ptr<Task> task) const {
    switch (task->predicted_class) {
        case WorkloadClass::LATENCY_CRITICAL:
            return base_quantum_ms_ * 0.5; // 2.0 ms: fast preemption & dispatch
        case WorkloadClass::IO_INTENSIVE:
            return base_quantum_ms_ * 0.75; // 3.0 ms
        case WorkloadClass::COMPUTE_INTENSIVE:
            return base_quantum_ms_ * 2.0; // 8.0 ms: cache locality preservation
        case WorkloadClass::BATCH:
            return base_quantum_ms_ * 3.0; // 12.0 ms: maximum batch throughput
    }
    return base_quantum_ms_;
}

bool WACDSScheduler::has_cpu_ready_tasks() const {
    return !cpu_queue_lc_.empty() || !cpu_queue_io_.empty() ||
           !cpu_queue_cpu_.empty() || !cpu_queue_batch_.empty();
}

size_t WACDSScheduler::cpu_queue_size() const {
    return cpu_queue_lc_.size() + cpu_queue_io_.size() +
           cpu_queue_cpu_.size() + cpu_queue_batch_.size();
}

void WACDSScheduler::enqueue_disk(std::shared_ptr<Task> task, double current_time_ms) {
    task->last_io_enqueue_time = current_time_ms;
    
    switch (task->predicted_class) {
        case WorkloadClass::LATENCY_CRITICAL:
            disk_queue_lc_.push_back(task);
            break;
        case WorkloadClass::IO_INTENSIVE:
            disk_queue_io_.push_back(task);
            break;
        case WorkloadClass::COMPUTE_INTENSIVE:
            disk_queue_cpu_.push_back(task);
            break;
        case WorkloadClass::BATCH:
            disk_queue_batch_.push_back(task);
            break;
    }

    // Check storage congestion state
    if (disk_queue_size() >= disk_congestion_threshold_) {
        is_storage_congested_ = true;
    }
}

std::shared_ptr<Task> WACDSScheduler::schedule_disk(double current_time_ms) {
    if (!has_disk_requests()) return nullptr;

    // 1. Urgency / Deadline Bypass check for Latency-Critical tasks
    for (auto it = disk_queue_lc_.begin(); it != disk_queue_lc_.end(); ++it) {
        double wait_so_far = current_time_ms - (*it)->last_io_enqueue_time;
        if ((*it)->deadline_ms > 0.0 && (current_time_ms + 5.0 >= (*it)->deadline_ms || wait_so_far > 10.0)) {
            auto urgent_task = *it;
            disk_queue_lc_.erase(it);
            urgent_task->io_wait_time_ms += (current_time_ms - urgent_task->last_io_enqueue_time);
            return urgent_task;
        }
    }

    // 2. Credit-based weighted dispatch
    std::shared_ptr<Task> selected = nullptr;

    if (!disk_queue_lc_.empty() && current_credits_lc_ > 0) {
        selected = disk_queue_lc_.front();
        disk_queue_lc_.pop_front();
        current_credits_lc_--;
    } else if (!disk_queue_io_.empty() && current_credits_io_ > 0) {
        selected = disk_queue_io_.front();
        disk_queue_io_.pop_front();
        current_credits_io_--;
    } else if (!disk_queue_cpu_.empty() && current_credits_cpu_ > 0) {
        selected = disk_queue_cpu_.front();
        disk_queue_cpu_.pop_front();
        current_credits_cpu_--;
    } else if (!disk_queue_batch_.empty() && current_credits_batch_ > 0) {
        selected = disk_queue_batch_.front();
        disk_queue_batch_.pop_front();
        current_credits_batch_--;
    } else {
        // Refill credits when exhausted
        refill_disk_credits();
        return schedule_disk(current_time_ms);
    }

    if (selected) {
        selected->io_wait_time_ms += (current_time_ms - selected->last_io_enqueue_time);
    }

    // Update congestion state
    if (disk_queue_size() < disk_congestion_threshold_ / 2) {
        is_storage_congested_ = false;
    }

    return selected;
}

bool WACDSScheduler::has_disk_requests() const {
    return !disk_queue_lc_.empty() || !disk_queue_io_.empty() ||
           !disk_queue_cpu_.empty() || !disk_queue_batch_.empty();
}

size_t WACDSScheduler::disk_queue_size() const {
    return disk_queue_lc_.size() + disk_queue_io_.size() +
           disk_queue_cpu_.size() + disk_queue_batch_.size();
}

void WACDSScheduler::on_cpu_phase_finished(std::shared_ptr<Task> task, double burst_duration_ms) {
    task->total_cpu_time_ms += burst_duration_ms;
    update_task_classification(task);
}

void WACDSScheduler::on_disk_io_finished(std::shared_ptr<Task> task, double io_duration_ms) {
    task->total_io_time_ms += io_duration_ms;
    
    // Cross-layer synergy: Latency-critical tasks get an unblock boost to execute immediately
    if (task->predicted_class == WorkloadClass::LATENCY_CRITICAL || task->predicted_class == WorkloadClass::IO_INTENSIVE) {
        task->io_unblock_boost = true;
    }
    
    update_task_classification(task);
}

void WACDSScheduler::periodic_profiler_tick(double /*current_time_ms*/) {
    // Check queue pressure and reset credit imbalance if needed
    if (disk_queue_size() >= disk_congestion_threshold_) {
        is_storage_congested_ = true;
    } else if (disk_queue_size() < disk_congestion_threshold_ / 2) {
        is_storage_congested_ = false;
    }
}

double WACDSScheduler::get_disk_congestion_level() const {
    return static_cast<double>(disk_queue_size()) / static_cast<double>(disk_congestion_threshold_);
}
