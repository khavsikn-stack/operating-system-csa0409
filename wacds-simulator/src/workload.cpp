#include "workload.hpp"
#include <cmath>
#include <algorithm>

TraceGenerator::TraceGenerator(unsigned int seed) : rng_(seed) {}

std::shared_ptr<Task> TraceGenerator::create_latency_critical_task(int id, double arrival_time) {
    auto task = std::make_shared<Task>();
    task->id = id;
    task->name = "LC_Microservice_" + std::to_string(id);
    task->true_class = WorkloadClass::LATENCY_CRITICAL;
    task->predicted_class = WorkloadClass::LATENCY_CRITICAL;
    task->arrival_time_ms = arrival_time;
    
    std::uniform_int_distribution<int> num_phases_dist(3, 5);
    std::uniform_real_distribution<double> cpu_burst_dist(0.4, 2.2); // 0.4 - 2.2 ms
    std::uniform_real_distribution<double> io_time_dist(1.5, 3.5);   // Fast storage lookup
    std::uniform_real_distribution<double> io_size_dist(4.0, 16.0);  // 4 - 16 KB
    
    int n = num_phases_dist(rng_);
    double total_estimated = 0.0;
    
    for (int i = 0; i < n; ++i) {
        if (i % 2 == 0) {
            double c = cpu_burst_dist(rng_);
            task->phases.push_back({PhaseType::CPU, c, 0.0, false});
            total_estimated += c;
        } else {
            double io_t = io_time_dist(rng_);
            double sz = io_size_dist(rng_);
            task->phases.push_back({PhaseType::DISK_IO, io_t, sz, false});
            total_estimated += io_t;
        }
    }
    
    // Tight SLA deadline: arrival + total_estimated * 2.2 (slack ratio)
    task->deadline_ms = arrival_time + total_estimated * 2.5;
    return task;
}

std::shared_ptr<Task> TraceGenerator::create_io_intensive_task(int id, double arrival_time) {
    auto task = std::make_shared<Task>();
    task->id = id;
    task->name = "IO_Database_" + std::to_string(id);
    task->true_class = WorkloadClass::IO_INTENSIVE;
    task->predicted_class = WorkloadClass::IO_INTENSIVE;
    task->arrival_time_ms = arrival_time;
    
    std::uniform_int_distribution<int> num_phases_dist(6, 10);
    std::uniform_real_distribution<double> cpu_burst_dist(1.0, 3.5);
    std::uniform_real_distribution<double> io_time_dist(4.0, 9.0);
    std::uniform_real_distribution<double> io_size_dist(16.0, 64.0);
    std::bernoulli_distribution write_dist(0.4);
    
    int n = num_phases_dist(rng_);
    double total_estimated = 0.0;
    for (int i = 0; i < n; ++i) {
        if (i % 2 == 0) {
            double c = cpu_burst_dist(rng_);
            task->phases.push_back({PhaseType::CPU, c, 0.0, false});
            total_estimated += c;
        } else {
            double io_t = io_time_dist(rng_);
            double sz = io_size_dist(rng_);
            task->phases.push_back({PhaseType::DISK_IO, io_t, sz, write_dist(rng_)});
            total_estimated += io_t;
        }
    }
    task->deadline_ms = arrival_time + total_estimated * 4.0;
    return task;
}

std::shared_ptr<Task> TraceGenerator::create_compute_intensive_task(int id, double arrival_time) {
    auto task = std::make_shared<Task>();
    task->id = id;
    task->name = "CPU_Analytics_" + std::to_string(id);
    task->true_class = WorkloadClass::COMPUTE_INTENSIVE;
    task->predicted_class = WorkloadClass::COMPUTE_INTENSIVE;
    task->arrival_time_ms = arrival_time;
    
    std::uniform_int_distribution<int> num_phases_dist(2, 4);
    std::uniform_real_distribution<double> cpu_burst_dist(25.0, 75.0);
    std::uniform_real_distribution<double> io_time_dist(2.0, 5.0);
    
    int n = num_phases_dist(rng_);
    double total_estimated = 0.0;
    for (int i = 0; i < n; ++i) {
        double c = cpu_burst_dist(rng_);
        task->phases.push_back({PhaseType::CPU, c, 0.0, false});
        total_estimated += c;
        if (i < n - 1) {
            double io_t = io_time_dist(rng_);
            task->phases.push_back({PhaseType::DISK_IO, io_t, 4.0, false});
            total_estimated += io_t;
        }
    }
    task->deadline_ms = 0.0; // Best effort / no strict latency deadline
    return task;
}

std::shared_ptr<Task> TraceGenerator::create_batch_task(int id, double arrival_time) {
    auto task = std::make_shared<Task>();
    task->id = id;
    task->name = "Batch_ETL_" + std::to_string(id);
    task->true_class = WorkloadClass::BATCH;
    task->predicted_class = WorkloadClass::BATCH;
    task->arrival_time_ms = arrival_time;
    
    std::uniform_int_distribution<int> num_phases_dist(4, 7);
    std::uniform_real_distribution<double> cpu_burst_dist(12.0, 30.0);
    std::uniform_real_distribution<double> io_time_dist(15.0, 40.0);
    std::uniform_real_distribution<double> io_size_dist(256.0, 1024.0); // Heavy bulk transfers
    std::bernoulli_distribution write_dist(0.7); // mostly bulk writes
    
    int n = num_phases_dist(rng_);
    for (int i = 0; i < n; ++i) {
        if (i % 2 == 0) {
            double io_t = io_time_dist(rng_);
            double sz = io_size_dist(rng_);
            task->phases.push_back({PhaseType::DISK_IO, io_t, sz, write_dist(rng_)});
        } else {
            double c = cpu_burst_dist(rng_);
            task->phases.push_back({PhaseType::CPU, c, 0.0, false});
        }
    }
    task->deadline_ms = 0.0;
    return task;
}

std::vector<std::shared_ptr<Task>> TraceGenerator::generate_workload_trace(
    int num_tasks,
    double arrival_rate_lambda,
    double lc_ratio,
    double io_ratio,
    double cpu_ratio,
    double batch_ratio
) {
    std::vector<std::shared_ptr<Task>> tasks;
    tasks.reserve(num_tasks);
    
    // Poisson arrival inter-arrival intervals: Exponential distribution
    // arrival_rate_lambda is in tasks per second -> tasks per ms is lambda / 1000.0
    double lambda_per_ms = arrival_rate_lambda / 1000.0;
    std::exponential_distribution<double> exp_dist(lambda_per_ms);
    std::uniform_real_distribution<double> class_dist(0.0, 1.0);
    
    double current_time = 0.0;
    
    for (int i = 0; i < num_tasks; ++i) {
        current_time += exp_dist(rng_);
        double r = class_dist(rng_);
        
        std::shared_ptr<Task> task;
        if (r < lc_ratio) {
            task = create_latency_critical_task(i + 1, current_time);
        } else if (r < lc_ratio + io_ratio) {
            task = create_io_intensive_task(i + 1, current_time);
        } else if (r < lc_ratio + io_ratio + cpu_ratio) {
            task = create_compute_intensive_task(i + 1, current_time);
        } else {
            task = create_batch_task(i + 1, current_time);
        }
        
        task->remaining_phase_duration = task->phases[0].duration_ms;
        tasks.push_back(task);
    }
    
    return tasks;
}
