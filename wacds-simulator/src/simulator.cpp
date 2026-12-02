#include "simulator.hpp"
#include <iostream>
#include <algorithm>
#include <numeric>
#include <cmath>

Simulator::Simulator(SchedulerType type, int num_cpu_cores, double disk_bandwidth_kb_per_ms)
    : type_(type), num_cores_(num_cpu_cores), disk_bandwidth_(disk_bandwidth_kb_per_ms),
      core_running_tasks_(num_cpu_cores, nullptr),
      core_slice_start_time_(num_cpu_cores, 0.0),
      core_scheduled_end_time_(num_cpu_cores, 0.0) {
    if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
        baseline_sched_ = std::make_unique<BaselineScheduler>(num_cores_);
    } else {
        wacds_sched_ = std::make_unique<WACDSScheduler>(num_cores_);
    }
}

void Simulator::load_tasks(const std::vector<std::shared_ptr<Task>>& tasks) {
    for (const auto& original : tasks) {
        auto t = std::make_shared<Task>(*original);
        t->current_phase_idx = 0;
        t->remaining_phase_duration = t->phases[0].duration_ms;
        t->start_time_ms = -1.0;
        t->finish_time_ms = -1.0;
        t->total_cpu_time_ms = 0.0;
        t->total_io_time_ms = 0.0;
        t->cpu_wait_time_ms = 0.0;
        t->io_wait_time_ms = 0.0;
        t->voluntary_switches = 0;
        t->involuntary_preemptions = 0;
        t->vruntime = 0.0;
        t->io_unblock_boost = false;

        Event ev;
        ev.timestamp_ms = t->arrival_time_ms;
        ev.type = EventType::TASK_ARRIVAL;
        ev.task = t;
        event_queue_.push(ev);
    }

    Event tick_ev;
    tick_ev.timestamp_ms = 10.0;
    tick_ev.type = EventType::PERIODIC_TICK;
    tick_ev.task = nullptr;
    event_queue_.push(tick_ev);
}

double Simulator::calculate_io_duration(const Phase& phase) {
    double base_controller_latency = (phase.is_write) ? 1.8 : 1.2;
    double transfer_time = phase.io_size_kb / disk_bandwidth_;
    return base_controller_latency + transfer_time;
}

void Simulator::check_and_apply_preemption() {
    if (type_ != SchedulerType::WACDS_COORDINATED) return;
    if (!wacds_sched_->has_cpu_ready_tasks()) return;

    // Check if there are Latency-Critical or Boosted tasks waiting
    for (int c = 0; c < num_cores_; ++c) {
        auto running = core_running_tasks_[c];
        if (running != nullptr && 
            (running->predicted_class == WorkloadClass::BATCH || running->predicted_class == WorkloadClass::COMPUTE_INTENSIVE)) {
            
            double elapsed = current_time_ms_ - core_slice_start_time_[c];
            // Ensure minimal granularity of 0.5ms before preemption to prevent thrashing
            if (elapsed >= 0.5) {
                // Preempt this core
                running->remaining_phase_duration -= elapsed;
                running->involuntary_preemptions++;
                total_busy_cpu_time_ms_ += elapsed;
                total_context_switches_++;
                
                wacds_sched_->on_cpu_phase_finished(running, elapsed);
                wacds_sched_->enqueue_cpu(running, current_time_ms_);
                
                core_running_tasks_[c] = nullptr;
                try_schedule_cpus();
                break;
            }
        }
    }
}

void Simulator::try_schedule_cpus() {
    for (int c = 0; c < num_cores_; ++c) {
        if (core_running_tasks_[c] == nullptr) {
            std::shared_ptr<Task> next_task = nullptr;
            double quantum = 4.0;

            if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
                if (baseline_sched_->has_cpu_ready_tasks()) {
                    next_task = baseline_sched_->schedule_cpu(c, current_time_ms_);
                    quantum = baseline_sched_->get_quantum(next_task);
                }
            } else {
                if (wacds_sched_->has_cpu_ready_tasks()) {
                    next_task = wacds_sched_->schedule_cpu(c, current_time_ms_);
                    quantum = wacds_sched_->get_quantum(next_task);
                }
            }

            if (next_task != nullptr) {
                core_running_tasks_[c] = next_task;
                core_slice_start_time_[c] = current_time_ms_;
                total_context_switches_++;
                
                if (next_task->start_time_ms < 0.0) {
                    next_task->start_time_ms = current_time_ms_;
                }

                double run_duration = std::min(quantum, next_task->remaining_phase_duration);
                core_scheduled_end_time_[c] = current_time_ms_ + run_duration;

                Event ev;
                ev.timestamp_ms = core_scheduled_end_time_[c];
                ev.task = next_task;
                ev.core_id = c;

                if (next_task->remaining_phase_duration <= quantum) {
                    ev.type = EventType::CPU_PHASE_COMPLETED;
                } else {
                    ev.type = EventType::CPU_QUANTUM_EXPIRED;
                }
                event_queue_.push(ev);
            }
        }
    }
}

void Simulator::try_schedule_disk() {
    if (active_disk_task_ == nullptr) {
        std::shared_ptr<Task> next_task = nullptr;
        if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
            if (baseline_sched_->has_disk_requests()) {
                next_task = baseline_sched_->schedule_disk(current_time_ms_);
            }
        } else {
            if (wacds_sched_->has_disk_requests()) {
                next_task = wacds_sched_->schedule_disk(current_time_ms_);
            }
        }

        if (next_task != nullptr) {
            active_disk_task_ = next_task;
            double io_time = calculate_io_duration(next_task->phases[next_task->current_phase_idx]);

            Event ev;
            ev.timestamp_ms = current_time_ms_ + io_time;
            ev.type = EventType::DISK_IO_COMPLETED;
            ev.task = next_task;
            event_queue_.push(ev);
        }
    }
}

void Simulator::handle_task_arrival(const Event& ev) {
    auto task = ev.task;
    if (task->phases[0].type == PhaseType::CPU) {
        if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
            baseline_sched_->enqueue_cpu(task, current_time_ms_);
        } else {
            wacds_sched_->enqueue_cpu(task, current_time_ms_);
        }
        try_schedule_cpus();
        check_and_apply_preemption();
    } else {
        if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
            baseline_sched_->enqueue_disk(task, current_time_ms_);
        } else {
            wacds_sched_->enqueue_disk(task, current_time_ms_);
        }
        try_schedule_disk();
    }
}

void Simulator::handle_cpu_quantum_expired(const Event& ev) {
    int core_id = ev.core_id;
    auto task = ev.task;
    if (core_running_tasks_[core_id] != task) return; // Already preempted

    double executed = current_time_ms_ - core_slice_start_time_[core_id];
    task->remaining_phase_duration -= executed;
    task->involuntary_preemptions++;
    total_busy_cpu_time_ms_ += executed;

    if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
        baseline_sched_->update_task_vruntime(task, executed);
        baseline_sched_->enqueue_cpu(task, current_time_ms_);
    } else {
        wacds_sched_->on_cpu_phase_finished(task, executed);
        wacds_sched_->enqueue_cpu(task, current_time_ms_);
    }

    core_running_tasks_[core_id] = nullptr;
    try_schedule_cpus();
}

void Simulator::handle_cpu_phase_completed(const Event& ev) {
    int core_id = ev.core_id;
    auto task = ev.task;
    if (core_running_tasks_[core_id] != task) return;

    double executed = current_time_ms_ - core_slice_start_time_[core_id];
    task->remaining_phase_duration = 0.0;
    task->voluntary_switches++;
    total_busy_cpu_time_ms_ += executed;

    if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
        baseline_sched_->update_task_vruntime(task, executed);
    } else {
        wacds_sched_->on_cpu_phase_finished(task, executed);
    }

    core_running_tasks_[core_id] = nullptr;
    task->current_phase_idx++;

    if (task->is_finished()) {
        task->finish_time_ms = current_time_ms_;
        completed_tasks_.push_back(task);
    } else {
        const auto& next_phase = task->phases[task->current_phase_idx];
        if (next_phase.type == PhaseType::DISK_IO) {
            if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
                baseline_sched_->enqueue_disk(task, current_time_ms_);
            } else {
                wacds_sched_->enqueue_disk(task, current_time_ms_);
            }
            try_schedule_disk();
        } else {
            task->remaining_phase_duration = next_phase.duration_ms;
            if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
                baseline_sched_->enqueue_cpu(task, current_time_ms_);
            } else {
                wacds_sched_->enqueue_cpu(task, current_time_ms_);
            }
        }
    }

    try_schedule_cpus();
    check_and_apply_preemption();
}

void Simulator::handle_disk_io_completed(const Event& ev) {
    auto task = ev.task;
    if (active_disk_task_ != task) return;

    double io_time = calculate_io_duration(task->phases[task->current_phase_idx]);
    total_busy_disk_time_ms_ += io_time;

    if (type_ == SchedulerType::WACDS_COORDINATED) {
        wacds_sched_->on_disk_io_finished(task, io_time);
    }

    active_disk_task_ = nullptr;
    task->current_phase_idx++;

    if (task->is_finished()) {
        task->finish_time_ms = current_time_ms_;
        completed_tasks_.push_back(task);
    } else {
        const auto& next_phase = task->phases[task->current_phase_idx];
        if (next_phase.type == PhaseType::CPU) {
            task->remaining_phase_duration = next_phase.duration_ms;
            if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
                baseline_sched_->enqueue_cpu(task, current_time_ms_);
            } else {
                wacds_sched_->enqueue_cpu(task, current_time_ms_);
            }
            try_schedule_cpus();
            check_and_apply_preemption();
        } else {
            if (type_ == SchedulerType::BASELINE_CFS_DEADLINE) {
                baseline_sched_->enqueue_disk(task, current_time_ms_);
            } else {
                wacds_sched_->enqueue_disk(task, current_time_ms_);
            }
        }
    }

    try_schedule_disk();
}

void Simulator::handle_periodic_tick(const Event& /*ev*/) {
    record_telemetry_sample();
    if (type_ == SchedulerType::WACDS_COORDINATED) {
        wacds_sched_->periodic_profiler_tick(current_time_ms_);
    }

    if (!event_queue_.empty()) {
        Event next_tick;
        next_tick.timestamp_ms = current_time_ms_ + 15.0;
        next_tick.type = EventType::PERIODIC_TICK;
        next_tick.task = nullptr;
        event_queue_.push(next_tick);
    }
}

void Simulator::record_telemetry_sample() {
    int active_cores = 0;
    for (int c = 0; c < num_cores_; ++c) {
        if (core_running_tasks_[c] != nullptr) active_cores++;
    }
    double cpu_util = static_cast<double>(active_cores) / num_cores_ * 100.0;
    double disk_util = (active_disk_task_ != nullptr) ? 100.0 : 0.0;

    int cpu_q = (type_ == SchedulerType::BASELINE_CFS_DEADLINE) 
                ? (int)baseline_sched_->cpu_queue_size() 
                : (int)wacds_sched_->cpu_queue_size();
    int disk_q = (type_ == SchedulerType::BASELINE_CFS_DEADLINE) 
                 ? (int)baseline_sched_->disk_queue_size() 
                 : (int)wacds_sched_->disk_queue_size();

    time_series_.push_back({current_time_ms_, cpu_util, disk_util, cpu_q, disk_q});
}

SimulationMetrics Simulator::run() {
    while (!event_queue_.empty()) {
        Event ev = event_queue_.top();
        event_queue_.pop();
        current_time_ms_ = ev.timestamp_ms;

        switch (ev.type) {
            case EventType::TASK_ARRIVAL:
                handle_task_arrival(ev);
                break;
            case EventType::CPU_QUANTUM_EXPIRED:
                handle_cpu_quantum_expired(ev);
                break;
            case EventType::CPU_PHASE_COMPLETED:
                handle_cpu_phase_completed(ev);
                break;
            case EventType::DISK_IO_COMPLETED:
                handle_disk_io_completed(ev);
                break;
            case EventType::PERIODIC_TICK:
                handle_periodic_tick(ev);
                break;
        }
    }

    return compute_metrics();
}

SimulationMetrics Simulator::compute_metrics() {
    SimulationMetrics m;
    m.scheduler_name = scheduler_type_to_string(type_);
    m.total_tasks = (int)completed_tasks_.size();
    m.completed_tasks = m.total_tasks;
    m.makespan_ms = current_time_ms_;
    m.total_context_switches = total_context_switches_;

    if (completed_tasks_.empty()) return m;

    std::vector<double> response_times;
    std::vector<double> turnaround_times;
    std::vector<double> lc_turnaround_times;
    std::vector<double> io_turnaround_times;
    std::vector<double> cpu_turnaround_times;
    std::vector<double> batch_turnaround_times;

    double total_resp = 0.0;
    double total_turn = 0.0;
    double total_cpu_wait = 0.0;
    double total_io_wait = 0.0;
    int misses = 0;

    for (const auto& t : completed_tasks_) {
        double resp = t->response_time();
        double turn = t->turnaround_time();
        response_times.push_back(resp);
        turnaround_times.push_back(turn);
        total_resp += resp;
        total_turn += turn;
        total_cpu_wait += t->cpu_wait_time_ms;
        total_io_wait += t->io_wait_time_ms;

        if (t->is_deadline_missed()) {
            misses++;
        }

        switch (t->true_class) {
            case WorkloadClass::LATENCY_CRITICAL:
                lc_turnaround_times.push_back(turn);
                break;
            case WorkloadClass::IO_INTENSIVE:
                io_turnaround_times.push_back(turn);
                break;
            case WorkloadClass::COMPUTE_INTENSIVE:
                cpu_turnaround_times.push_back(turn);
                break;
            case WorkloadClass::BATCH:
                batch_turnaround_times.push_back(turn);
                break;
        }
    }

    std::sort(response_times.begin(), response_times.end());
    std::sort(turnaround_times.begin(), turnaround_times.end());
    std::sort(lc_turnaround_times.begin(), lc_turnaround_times.end());

    m.avg_response_time_ms = total_resp / m.total_tasks;
    m.avg_turnaround_time_ms = total_turn / m.total_tasks;
    m.avg_cpu_wait_time_ms = total_cpu_wait / m.total_tasks;
    m.avg_io_wait_time_ms = total_io_wait / m.total_tasks;

    size_t p50_idx = static_cast<size_t>(response_times.size() * 0.50);
    size_t p95_idx = static_cast<size_t>(response_times.size() * 0.95);
    size_t p99_idx = static_cast<size_t>(response_times.size() * 0.99);

    m.p50_response_time_ms = response_times[std::min(p50_idx, response_times.size() - 1)];
    m.p95_response_time_ms = response_times[std::min(p95_idx, response_times.size() - 1)];
    m.p99_response_time_ms = response_times[std::min(p99_idx, response_times.size() - 1)];

    size_t t_p50_idx = static_cast<size_t>(turnaround_times.size() * 0.50);
    size_t t_p95_idx = static_cast<size_t>(turnaround_times.size() * 0.95);
    size_t t_p99_idx = static_cast<size_t>(turnaround_times.size() * 0.99);

    m.p50_turnaround_time_ms = turnaround_times[std::min(t_p50_idx, turnaround_times.size() - 1)];
    m.p95_turnaround_time_ms = turnaround_times[std::min(t_p95_idx, turnaround_times.size() - 1)];
    m.p99_turnaround_time_ms = turnaround_times[std::min(t_p99_idx, turnaround_times.size() - 1)];

    if (!lc_turnaround_times.empty()) {
        m.lc_avg_turnaround_ms = std::accumulate(lc_turnaround_times.begin(), lc_turnaround_times.end(), 0.0) / lc_turnaround_times.size();
        size_t lc_p99 = static_cast<size_t>(lc_turnaround_times.size() * 0.99);
        m.lc_p99_turnaround_ms = lc_turnaround_times[std::min(lc_p99, lc_turnaround_times.size() - 1)];
    }
    if (!io_turnaround_times.empty()) {
        m.io_avg_turnaround_ms = std::accumulate(io_turnaround_times.begin(), io_turnaround_times.end(), 0.0) / io_turnaround_times.size();
    }
    if (!cpu_turnaround_times.empty()) {
        m.cpu_avg_turnaround_ms = std::accumulate(cpu_turnaround_times.begin(), cpu_turnaround_times.end(), 0.0) / cpu_turnaround_times.size();
    }
    if (!batch_turnaround_times.empty()) {
        m.batch_avg_turnaround_ms = std::accumulate(batch_turnaround_times.begin(), batch_turnaround_times.end(), 0.0) / batch_turnaround_times.size();
    }

    m.deadline_misses = misses;
    m.deadline_miss_rate_pct = (static_cast<double>(misses) / m.total_tasks) * 100.0;

    double max_possible_cpu = m.makespan_ms * num_cores_;
    m.cpu_utilization_pct = (max_possible_cpu > 0.0) ? (total_busy_cpu_time_ms_ / max_possible_cpu) * 100.0 : 0.0;
    m.disk_utilization_pct = (m.makespan_ms > 0.0) ? (total_busy_disk_time_ms_ / m.makespan_ms) * 100.0 : 0.0;

    return m;
}
