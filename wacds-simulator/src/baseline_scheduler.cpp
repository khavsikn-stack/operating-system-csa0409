#include "baseline_scheduler.hpp"
#include <algorithm>

BaselineScheduler::BaselineScheduler(int num_cpu_cores, double quantum_ms)
    : num_cores_(num_cpu_cores), base_quantum_ms_(quantum_ms), min_vruntime_(0.0) {}

void BaselineScheduler::enqueue_cpu(std::shared_ptr<Task> task, double current_time_ms) {
    task->last_ready_enqueue_time = current_time_ms;
    // Standard Linux CFS: initialize or normalize vruntime to prevent starvation or unfair advantage
    if (task->vruntime < min_vruntime_) {
        task->vruntime = min_vruntime_;
    }
    
    // Insert into sorted ready queue by vruntime
    auto it = std::lower_bound(cpu_ready_queue_.begin(), cpu_ready_queue_.end(), task,
        [](const std::shared_ptr<Task>& a, const std::shared_ptr<Task>& b) {
            return a->vruntime < b->vruntime;
        });
    cpu_ready_queue_.insert(it, task);
}

std::shared_ptr<Task> BaselineScheduler::schedule_cpu(int /*core_id*/, double current_time_ms) {
    if (cpu_ready_queue_.empty()) return nullptr;
    
    auto task = cpu_ready_queue_.front();
    cpu_ready_queue_.erase(cpu_ready_queue_.begin());
    
    // Accumulate CPU wait time
    task->cpu_wait_time_ms += (current_time_ms - task->last_ready_enqueue_time);
    
    if (!cpu_ready_queue_.empty()) {
        min_vruntime_ = cpu_ready_queue_.front()->vruntime;
    }
    return task;
}

double BaselineScheduler::get_quantum(std::shared_ptr<Task> /*task*/) const {
    return base_quantum_ms_;
}

bool BaselineScheduler::has_cpu_ready_tasks() const {
    return !cpu_ready_queue_.empty();
}

size_t BaselineScheduler::cpu_queue_size() const {
    return cpu_ready_queue_.size();
}

void BaselineScheduler::update_task_vruntime(std::shared_ptr<Task> task, double execution_time_ms) {
    task->vruntime += execution_time_ms;
    if (min_vruntime_ < task->vruntime && !cpu_ready_queue_.empty()) {
        min_vruntime_ = std::min(min_vruntime_, cpu_ready_queue_.front()->vruntime);
    }
}

void BaselineScheduler::enqueue_disk(std::shared_ptr<Task> task, double current_time_ms) {
    task->last_io_enqueue_time = current_time_ms;
    disk_queue_.push_back(task);
}

std::shared_ptr<Task> BaselineScheduler::schedule_disk(double current_time_ms) {
    if (disk_queue_.empty()) return nullptr;
    
    auto task = disk_queue_.front();
    disk_queue_.pop_front();
    
    // Accumulate Disk wait time
    task->io_wait_time_ms += (current_time_ms - task->last_io_enqueue_time);
    return task;
}

bool BaselineScheduler::has_disk_requests() const {
    return !disk_queue_.empty();
}

size_t BaselineScheduler::disk_queue_size() const {
    return disk_queue_.size();
}
