#include "wacds_engine.hpp"
#include <sstream>
#include <iomanip>
#include <cmath>
#include <algorithm>

WACDSEngine::WACDSEngine(StorageType storage_type) : storage_type_(storage_type) {}

void WACDSEngine::set_storage_type(StorageType st) {
    storage_type_ = st;
}

void WACDSEngine::set_workload(const std::vector<FrameworkProcess>& processes) {
    input_processes_ = processes;
}

std::vector<FrameworkProcess> WACDSEngine::create_user_10_process_preset() {
    return {
        // pid, name, arrival, cpu_burst, rem_cpu, priority (1=high), has_io, track, io_ms, rem_io, is_interactive
        {1,  "P1 (Heavy Calc)",    0.0, 45.0, 45.0, 3, false, -1,   0.0,  0.0,  false},
        {2,  "P2 (File Reader)",   1.0, 4.0,  4.0,  2, true,  120, 22.0, 22.0, false},
        {3,  "P3 (User Query)",    2.0, 3.0,  3.0,  1, true,  45,  12.0, 12.0, true },
        {4,  "P4 (Backup Daemon)", 3.0, 30.0, 30.0, 5, true,  180, 40.0, 40.0, false},
        {5,  "P5 (API Gateway)",   4.0, 2.0,  2.0,  1, false, -1,   0.0,  0.0,  true },
        {6,  "P6 (OLTP Database)", 5.0, 6.0,  6.0,  2, true,  135, 18.0, 18.0, false},
        {7,  "P7 (ML Cruncher)",   6.0, 50.0, 50.0, 4, false, -1,   0.0,  0.0,  false},
        {8,  "P8 (File Indexer)",  7.0, 5.0,  5.0,  2, true,  115, 15.0, 15.0, false},
        {9,  "P9 (Cache Check)",   8.0, 1.5,  1.5,  1, true,  52,  8.0,  8.0,  true },
        {10, "P10 (ETL Report)",   9.0, 25.0, 25.0, 4, true,  170, 35.0, 35.0, false}
    };
}

std::vector<FrameworkProcess> WACDSEngine::create_cpu_intensive_preset() {
    return {
        {1, "P1 (Matrix Mult)",  0.0, 60.0, 60.0, 2, false, -1, 0.0, 0.0, false},
        {2, "P2 (Crypto Hash)",  2.0, 55.0, 55.0, 2, false, -1, 0.0, 0.0, false},
        {3, "P3 (Compression)",  3.0, 40.0, 40.0, 3, false, -1, 0.0, 0.0, false},
        {4, "P4 (Simulation)",   5.0, 75.0, 75.0, 3, false, -1, 0.0, 0.0, false},
        {5, "P5 (Ray Tracer)",   6.0, 80.0, 80.0, 2, false, -1, 0.0, 0.0, false}
    };
}

std::vector<FrameworkProcess> WACDSEngine::create_io_intensive_preset() {
    return {
        {1, "P1 (DB Scan)",       0.0, 4.0, 4.0, 2, true, 140, 30.0, 30.0, false},
        {2, "P2 (Log Flush)",     1.0, 2.0, 2.0, 3, true, 185, 45.0, 45.0, false},
        {3, "P3 (Blob Reader)",   2.0, 3.0, 3.0, 2, true, 95,  35.0, 35.0, false},
        {4, "P4 (Index Lookup)",  3.0, 2.5, 2.5, 1, true, 50,  20.0, 20.0, false},
        {5, "P5 (Disk Merge)",    4.0, 5.0, 5.0, 3, true, 160, 50.0, 50.0, false}
    };
}

std::vector<FrameworkProcess> WACDSEngine::create_interactive_preset() {
    return {
        {1, "P1 (UI Event)",     0.0, 2.0, 2.0, 1, false, -1, 0.0, 0.0, true},
        {2, "P2 (Key-Val Get)",  1.0, 1.5, 1.5, 1, true,  42, 6.0, 6.0, true},
        {3, "P3 (Search Suggest)",2.0, 3.0, 3.0, 1, true,  48, 8.0, 8.0, true},
        {4, "P4 (Auth Token)",   2.5, 2.0, 2.0, 1, false, -1, 0.0, 0.0, true},
        {5, "P5 (Cart Update)",  3.0, 2.5, 2.5, 1, true,  55, 7.0, 7.0, true}
    };
}

AnalysisResult WACDSEngine::analyze_and_select_policy() {
    AnalysisResult res;
    if (input_processes_.empty()) return res;

    double total_cpu = 0.0;
    double total_io = 0.0;
    int interactive_count = 0;
    int io_count = 0;

    for (const auto& p : input_processes_) {
        total_cpu += p.cpu_burst_ms;
        if (p.has_disk_io) {
            total_io += p.disk_io_ms;
            io_count++;
        }
        if (p.is_interactive || p.priority == 1) {
            interactive_count++;
        }
    }

    int n = static_cast<int>(input_processes_.size());
    res.avg_cpu_burst_ms = total_cpu / n;
    res.io_ratio = (total_cpu + total_io > 0) ? (total_io / (total_cpu + total_io)) : 0.0;
    res.interactive_ratio = static_cast<double>(interactive_count) / n;

    // Step 2 Classification Logic
    if (res.interactive_ratio >= 0.30 && res.io_ratio >= 0.20) {
        res.detected_workload = WorkloadCategory::MIXED;
    } else if (res.io_ratio >= 0.50 || (double)io_count / n >= 0.60) {
        res.detected_workload = WorkloadCategory::IO_INTENSIVE;
    } else if (res.interactive_ratio >= 0.50) {
        res.detected_workload = WorkloadCategory::INTERACTIVE;
    } else {
        res.detected_workload = WorkloadCategory::CPU_INTENSIVE;
    }

    // Step 3 CPU Scheduling Policy Selection
    switch (res.detected_workload) {
        case WorkloadCategory::INTERACTIVE:
            res.selected_cpu_algo = CpuAlgorithm::ROUND_ROBIN;
            res.dynamic_quantum_ms = 3.0;
            res.cpu_selection_reason = "Interactive tasks detected. Selected Round Robin with low quantum (3.0 ms) to minimize response time and guarantee immediate CPU turnaround.";
            break;
        case WorkloadCategory::CPU_INTENSIVE:
            res.selected_cpu_algo = CpuAlgorithm::SHORTEST_JOB_FIRST;
            res.dynamic_quantum_ms = 10.0;
            res.cpu_selection_reason = "Compute-heavy tasks detected with varied burst lengths. Selected Shortest Job First (SJF) to minimize average waiting time and eliminate queue backlog.";
            break;
        case WorkloadCategory::IO_INTENSIVE:
            res.selected_cpu_algo = CpuAlgorithm::ROUND_ROBIN;
            res.dynamic_quantum_ms = 4.0;
            res.cpu_selection_reason = "I/O-intensive workload detected. Selected Round Robin so processes can quickly run their initial CPU burst and dispatch disk requests to maximize overlap.";
            break;
        case WorkloadCategory::MIXED:
            res.selected_cpu_algo = CpuAlgorithm::ADAPTIVE_HYBRID;
            res.dynamic_quantum_ms = 4.0;
            res.cpu_selection_reason = "Mixed workload with both interactive microservices and background batch tasks. Selected Adaptive Hybrid (Priority preemption + Dynamic Round Robin) to protect interactive SLAs while sustaining batch throughput.";
            break;
    }

    // Step 4 Disk Scheduling Policy Selection (accounts for HDD vs SSD)
    if (storage_type_ == StorageType::MODERN_SSD) {
        res.selected_disk_algo = DiskAlgorithm::SSD_TAGGED_DISPATCH;
        res.disk_selection_reason = "Modern Solid State Drive (SSD) detected. Flash memory has negligible mechanical seek latency. Selected SSD Tagged Direct Dispatch to exploit parallel NAND flash channels with minimal queue overhead.";
    } else {
        // Traditional HDD: Seek time is significant!
        if (res.detected_workload == WorkloadCategory::INTERACTIVE || res.detected_workload == WorkloadCategory::MIXED) {
            res.selected_disk_algo = DiskAlgorithm::SSTF;
            res.disk_selection_reason = "Traditional HDD detected. Selected Shortest Seek Time First (SSTF) to aggressively minimize disk head seek distance between cylinders, reducing latency for waiting processes.";
        } else {
            res.selected_disk_algo = DiskAlgorithm::SCAN;
            res.disk_selection_reason = "Traditional HDD with heavy batch I/O detected. Selected SCAN (Elevator Algorithm) to ensure smooth unidirectional head sweep, preventing outer-track starvation.";
        }
    }

    current_analysis_ = res;
    return res;
}

double WACDSEngine::calculate_disk_service_time(
    int current_track, 
    int target_track, 
    double base_io_time, 
    double& out_seek_distance
) {
    if (storage_type_ == StorageType::MODERN_SSD || target_track < 0 || current_track < 0) {
        out_seek_distance = 0.0;
        return base_io_time;
    }
    // HDD Seek model: base seek 2.0 ms + 0.1 ms per cylinder difference
    double dist = std::abs(target_track - current_track);
    out_seek_distance = dist;
    double seek_time = 2.0 + (dist * 0.08);
    return base_io_time + seek_time;
}

void WACDSEngine::run_simulation(bool workload_aware) {
    active_processes_ = input_processes_;
    gantt_trace_.clear();

    if (workload_aware) {
        analyze_and_select_policy();
    }

    double current_time = 0.0;
    int current_head_track = 50; // Initial HDD head position
    double total_head_movement = 0.0;
    double total_busy_cpu = 0.0;
    double total_busy_disk = 0.0;

    int completed_count = 0;
    int total_n = static_cast<int>(active_processes_.size());

    // CPU and Disk queues (pointers to active_processes_)
    std::vector<int> ready_cpu_pids;
    std::vector<int> pending_disk_pids;

    int active_cpu_pid = -1;
    double cpu_slice_end = -1.0;

    int active_disk_pid = -1;
    double disk_slice_end = -1.0;

    auto get_process = [this](int pid) -> FrameworkProcess* {
        for (auto& p : active_processes_) {
            if (p.pid == pid) return &p;
        }
        return nullptr;
    };

    while (completed_count < total_n) {
        // 1. Check newly arriving processes
        for (auto& p : active_processes_) {
            if (p.state == ProcessState::NOT_ARRIVED && p.arrival_time_ms <= current_time) {
                p.state = ProcessState::READY_CPU;
                ready_cpu_pids.push_back(p.pid);
            }
        }

        // 2. Check if active CPU process finished its slice or burst
        if (active_cpu_pid != -1 && current_time >= cpu_slice_end) {
            auto proc = get_process(active_cpu_pid);
            if (proc->remaining_cpu_ms <= 0.001) {
                // CPU phase complete!
                if (proc->has_disk_io && proc->remaining_io_ms > 0.0) {
                    // Step 5: Process executes on CPU -> requests disk data -> waits while I/O pending!
                    proc->state = ProcessState::WAITING_DISK_IO;
                    pending_disk_pids.push_back(proc->pid);
                } else {
                    // Entire process completed!
                    proc->state = ProcessState::TERMINATED;
                    proc->finish_time_ms = current_time;
                    proc->turnaround_time_ms = proc->finish_time_ms - proc->arrival_time_ms;
                    proc->waiting_time_ms = proc->turnaround_time_ms - proc->cpu_burst_ms - (proc->has_disk_io ? proc->disk_io_ms : 0.0);
                    if (proc->waiting_time_ms < 0) proc->waiting_time_ms = 0.0;
                    completed_count++;
                }
            } else {
                // Quantum expired; re-queue in ready queue
                proc->state = ProcessState::READY_CPU;
                ready_cpu_pids.push_back(proc->pid);
            }
            active_cpu_pid = -1;
        }

        // 3. Check if active Disk operation finished
        if (active_disk_pid != -1 && current_time >= disk_slice_end) {
            auto proc = get_process(active_disk_pid);
            proc->remaining_io_ms = 0.0;
            
            // Step 5: When disk operation finishes, waiting process becomes ready again!
            proc->state = ProcessState::READY_CPU;
            
            // In Workload-Aware mode, boosted interactive tasks go to front of CPU queue
            if (workload_aware && (proc->is_interactive || proc->priority == 1)) {
                ready_cpu_pids.insert(ready_cpu_pids.begin(), proc->pid);
            } else {
                ready_cpu_pids.push_back(proc->pid);
            }
            active_disk_pid = -1;
        }

        // 4. Schedule Disk if idle and requests pending
        if (active_disk_pid == -1 && !pending_disk_pids.empty()) {
            size_t chosen_idx = 0;

            if (workload_aware && storage_type_ == StorageType::TRADITIONAL_HDD && current_analysis_.selected_disk_algo == DiskAlgorithm::SSTF) {
                // SSTF: pick request with closest track to current_head_track
                double min_dist = 1e9;
                for (size_t i = 0; i < pending_disk_pids.size(); ++i) {
                    auto p = get_process(pending_disk_pids[i]);
                    double dist = std::abs(p->disk_track - current_head_track);
                    if (dist < min_dist) {
                        min_dist = dist;
                        chosen_idx = i;
                    }
                }
            } else {
                // FCFS / Tagged FIFO
                chosen_idx = 0;
            }

            active_disk_pid = pending_disk_pids[chosen_idx];
            pending_disk_pids.erase(pending_disk_pids.begin() + chosen_idx);

            auto proc = get_process(active_disk_pid);
            double seek_dist = 0.0;
            double service_time = calculate_disk_service_time(current_head_track, proc->disk_track, proc->remaining_io_ms, seek_dist);
            total_head_movement += seek_dist;
            if (proc->disk_track >= 0) current_head_track = proc->disk_track;

            disk_slice_end = current_time + service_time;
            total_busy_disk += service_time;

            gantt_trace_.push_back({"DISK", proc->pid, proc->name, current_time, disk_slice_end, proc->disk_track});
        }

        // 5. Schedule CPU if idle and ready tasks exist
        if (active_cpu_pid == -1 && !ready_cpu_pids.empty()) {
            size_t chosen_idx = 0;

            if (workload_aware) {
                if (current_analysis_.selected_cpu_algo == CpuAlgorithm::SHORTEST_JOB_FIRST) {
                    // SJF: pick task with shortest remaining_cpu_ms
                    double min_burst = 1e9;
                    for (size_t i = 0; i < ready_cpu_pids.size(); ++i) {
                        auto p = get_process(ready_cpu_pids[i]);
                        if (p->remaining_cpu_ms < min_burst) {
                            min_burst = p->remaining_cpu_ms;
                            chosen_idx = i;
                        }
                    }
                } else if (current_analysis_.selected_cpu_algo == CpuAlgorithm::PRIORITY_SCHEDULING) {
                    // Priority: pick highest priority (lowest number)
                    int best_prio = 999;
                    for (size_t i = 0; i < ready_cpu_pids.size(); ++i) {
                        auto p = get_process(ready_cpu_pids[i]);
                        if (p->priority < best_prio) {
                            best_prio = p->priority;
                            chosen_idx = i;
                        }
                    }
                } else {
                    // Adaptive Hybrid / Round Robin
                    // Priority check first for interactive/priority 1 tasks
                    bool found_high_prio = false;
                    for (size_t i = 0; i < ready_cpu_pids.size(); ++i) {
                        auto p = get_process(ready_cpu_pids[i]);
                        if (p->is_interactive || p->priority == 1) {
                            chosen_idx = i;
                            found_high_prio = true;
                            break;
                        }
                    }
                    if (!found_high_prio) chosen_idx = 0;
                }
            } else {
                // Traditional: Pure FCFS
                chosen_idx = 0;
            }

            active_cpu_pid = ready_cpu_pids[chosen_idx];
            ready_cpu_pids.erase(ready_cpu_pids.begin() + chosen_idx);

            auto proc = get_process(active_cpu_pid);
            proc->state = ProcessState::RUNNING_CPU;
            if (proc->start_time_ms < 0) {
                proc->start_time_ms = current_time;
                proc->response_time_ms = proc->start_time_ms - proc->arrival_time_ms;
            }

            double quantum = (workload_aware) ? current_analysis_.dynamic_quantum_ms : 1000.0; // traditional non-preemptive
            double run_time = std::min(proc->remaining_cpu_ms, quantum);
            proc->remaining_cpu_ms -= run_time;
            total_busy_cpu += run_time;

            cpu_slice_end = current_time + run_time;
            gantt_trace_.push_back({"CPU", proc->pid, proc->name, current_time, cpu_slice_end, -1});
        }

        // 6. Time advancement: jump to next discrete event
        double next_time = 1e9;
        if (active_cpu_pid != -1) next_time = std::min(next_time, cpu_slice_end);
        if (active_disk_pid != -1) next_time = std::min(next_time, disk_slice_end);
        for (const auto& p : active_processes_) {
            if (p.state == ProcessState::NOT_ARRIVED && p.arrival_time_ms > current_time) {
                next_time = std::min(next_time, p.arrival_time_ms);
            }
        }

        if (next_time == 1e9 || next_time <= current_time) {
            current_time += 0.5;
        } else {
            current_time = next_time;
        }
    }

    // Step 6: Measure Performance
    performance_.framework_mode = workload_aware ? "Workload-Aware Framework" : "Traditional (Static)";
    performance_.total_processes = total_n;
    performance_.total_makespan_ms = current_time;
    performance_.total_head_movement_tracks = total_head_movement;

    double sum_wait = 0.0, sum_resp = 0.0, sum_turn = 0.0;
    int disk_ops = 0;

    for (const auto& p : active_processes_) {
        sum_wait += p.waiting_time_ms;
        sum_resp += p.response_time_ms;
        sum_turn += p.turnaround_time_ms;
        if (p.has_disk_io) disk_ops++;
    }

    performance_.avg_waiting_time_ms = sum_wait / total_n;
    performance_.avg_response_time_ms = sum_resp / total_n;
    performance_.avg_turnaround_time_ms = sum_turn / total_n;
    performance_.cpu_utilization_pct = (performance_.total_makespan_ms > 0) ? (total_busy_cpu / performance_.total_makespan_ms * 100.0) : 0.0;
    performance_.disk_throughput_ops_per_sec = (performance_.total_makespan_ms > 0) ? (disk_ops / (performance_.total_makespan_ms / 1000.0)) : 0.0;
}

FrameworkPerformance WACDSEngine::get_performance() const {
    return performance_;
}

const std::vector<GanttSlice>& WACDSEngine::get_gantt_trace() const {
    return gantt_trace_;
}

const std::vector<FrameworkProcess>& WACDSEngine::get_processed_tasks() const {
    return active_processes_;
}

void WACDSEngine::run_comparative_evaluation(
    FrameworkPerformance& out_traditional,
    FrameworkPerformance& out_wacds
) {
    // 1. Run Traditional Baseline (Static FCFS CPU + FCFS Disk)
    run_simulation(false);
    out_traditional = performance_;

    // 2. Run Proposed Workload-Aware Framework
    run_simulation(true);
    out_wacds = performance_;
}

static std::string escape_json(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

std::string WACDSEngine::export_full_comparison_json(
    const FrameworkPerformance& trad,
    const FrameworkPerformance& wacds
) const {
    auto perf_to_json = [](const FrameworkPerformance& pf) {
        std::ostringstream pss;
        pss << "{\n"
            << "      \"mode\": \"" << escape_json(pf.framework_mode) << "\",\n"
            << "      \"total_processes\": " << pf.total_processes << ",\n"
            << "      \"avg_waiting_time\": " << pf.avg_waiting_time_ms << ",\n"
            << "      \"avg_response_time\": " << pf.avg_response_time_ms << ",\n"
            << "      \"avg_turnaround_time\": " << pf.avg_turnaround_time_ms << ",\n"
            << "      \"cpu_utilization\": " << pf.cpu_utilization_pct << ",\n"
            << "      \"disk_throughput\": " << pf.disk_throughput_ops_per_sec << ",\n"
            << "      \"makespan\": " << pf.total_makespan_ms << ",\n"
            << "      \"head_movement\": " << pf.total_head_movement_tracks << "\n"
            << "    }";
        return pss.str();
    };

    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"storage_type\": \"" << escape_json(storage_type_to_string(storage_type_)) << "\",\n";
    ss << "  \"detected_workload\": \"" << escape_json(workload_category_to_string(current_analysis_.detected_workload)) << "\",\n";
    ss << "  \"avg_cpu_burst\": " << current_analysis_.avg_cpu_burst_ms << ",\n";
    ss << "  \"io_ratio\": " << current_analysis_.io_ratio << ",\n";
    ss << "  \"interactive_ratio\": " << current_analysis_.interactive_ratio << ",\n";
    ss << "  \"dynamic_quantum\": " << current_analysis_.dynamic_quantum_ms << ",\n";
    ss << "  \"cpu_algorithm\": \"" << escape_json(cpu_algorithm_to_string(current_analysis_.selected_cpu_algo)) << "\",\n";
    ss << "  \"cpu_reason\": \"" << escape_json(current_analysis_.cpu_selection_reason) << "\",\n";
    ss << "  \"disk_algorithm\": \"" << escape_json(disk_algorithm_to_string(current_analysis_.selected_disk_algo)) << "\",\n";
    ss << "  \"disk_reason\": \"" << escape_json(current_analysis_.disk_selection_reason) << "\",\n";
    ss << "  \"traditional\": " << perf_to_json(trad) << ",\n";
    ss << "  \"performance\": " << perf_to_json(wacds) << ",\n";

    ss << "  \"gantt\": [\n";
    for (size_t i = 0; i < gantt_trace_.size(); ++i) {
        const auto& g = gantt_trace_[i];
        bool is_inter = false;
        for (const auto& p : active_processes_) {
            if (p.pid == g.pid) { is_inter = p.is_interactive; break; }
        }
        ss << "    {\"resource\": \"" << g.resource << "\", \"pid\": " << g.pid
           << ", \"name\": \"" << escape_json(g.process_name) << "\", \"start\": " << g.start_time
           << ", \"end\": " << g.end_time << ", \"track\": " << g.track
           << ", \"interactive\": " << (is_inter ? "true" : "false") << "}"
           << (i + 1 < gantt_trace_.size() ? "," : "") << "\n";
    }
    ss << "  ],\n";

    ss << "  \"processes\": [\n";
    for (size_t i = 0; i < active_processes_.size(); ++i) {
        const auto& p = active_processes_[i];
        ss << "    {\"pid\": " << p.pid << ", \"name\": \"" << escape_json(p.name)
           << "\", \"wait\": " << p.waiting_time_ms
           << ", \"response\": " << p.response_time_ms
           << ", \"turnaround\": " << p.turnaround_time_ms << "}"
           << (i + 1 < active_processes_.size() ? "," : "") << "\n";
    }
    ss << "  ]\n";
    ss << "}\n";
    return ss.str();
}

std::string WACDSEngine::export_simulation_json() const {
    std::ostringstream ss;
    ss << "{\n";
    ss << "  \"storage_type\": \"" << storage_type_to_string(storage_type_) << "\",\n";
    ss << "  \"detected_workload\": \"" << workload_category_to_string(current_analysis_.detected_workload) << "\",\n";
    ss << "  \"cpu_algorithm\": \"" << cpu_algorithm_to_string(current_analysis_.selected_cpu_algo) << "\",\n";
    ss << "  \"cpu_reason\": \"" << current_analysis_.cpu_selection_reason << "\",\n";
    ss << "  \"disk_algorithm\": \"" << disk_algorithm_to_string(current_analysis_.selected_disk_algo) << "\",\n";
    ss << "  \"disk_reason\": \"" << current_analysis_.disk_selection_reason << "\",\n";
    ss << "  \"performance\": {\n";
    ss << "    \"mode\": \"" << performance_.framework_mode << "\",\n";
    ss << "    \"total_processes\": " << performance_.total_processes << ",\n";
    ss << "    \"avg_waiting_time\": " << performance_.avg_waiting_time_ms << ",\n";
    ss << "    \"avg_response_time\": " << performance_.avg_response_time_ms << ",\n";
    ss << "    \"avg_turnaround_time\": " << performance_.avg_turnaround_time_ms << ",\n";
    ss << "    \"cpu_utilization\": " << performance_.cpu_utilization_pct << ",\n";
    ss << "    \"disk_throughput\": " << performance_.disk_throughput_ops_per_sec << ",\n";
    ss << "    \"makespan\": " << performance_.total_makespan_ms << ",\n";
    ss << "    \"head_movement\": " << performance_.total_head_movement_tracks << "\n";
    ss << "  },\n";
    
    // Gantt trace
    ss << "  \"gantt\": [\n";
    for (size_t i = 0; i < gantt_trace_.size(); ++i) {
        const auto& g = gantt_trace_[i];
        ss << "    {\"resource\": \"" << g.resource << "\", \"pid\": " << g.pid
           << ", \"name\": \"" << g.process_name << "\", \"start\": " << g.start_time
           << ", \"end\": " << g.end_time << ", \"track\": " << g.track << "}"
           << (i + 1 < gantt_trace_.size() ? "," : "") << "\n";
    }
    ss << "  ],\n";

    // Process details
    ss << "  \"processes\": [\n";
    for (size_t i = 0; i < active_processes_.size(); ++i) {
        const auto& p = active_processes_[i];
        ss << "    {\"pid\": " << p.pid << ", \"name\": \"" << p.name
           << "\", \"wait\": " << p.waiting_time_ms
           << ", \"response\": " << p.response_time_ms
           << ", \"turnaround\": " << p.turnaround_time_ms << "}"
           << (i + 1 < active_processes_.size() ? "," : "") << "\n";
    }
    ss << "  ]\n";
    ss << "}\n";
    return ss.str();
}
