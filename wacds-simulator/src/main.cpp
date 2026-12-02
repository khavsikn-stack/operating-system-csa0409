#include "wacds_engine.hpp"

#include <iostream>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <filesystem>

namespace fs = std::filesystem;

void print_user_requested_table(const AnalysisResult& analysis, const FrameworkPerformance& perf) {
    std::cout << "\n+-------------------------+-------------------------------------------------------+\n";
    std::cout << "| Parameter               | Framework Output                                      |\n";
    std::cout << "+-------------------------+-------------------------------------------------------+\n";
    std::cout << "| Total Processes         | " << std::left << std::setw(53) << perf.total_processes << " |\n";
    std::cout << "| Detected Workload       | " << std::left << std::setw(53) << workload_category_to_string(analysis.detected_workload) << " |\n";
    std::cout << "| CPU Algorithm Selected  | " << std::left << std::setw(53) << cpu_algorithm_to_string(analysis.selected_cpu_algo) << " |\n";
    std::cout << "| Disk Algorithm Selected | " << std::left << std::setw(53) << disk_algorithm_to_string(analysis.selected_disk_algo) << " |\n";
    std::cout << "| Dynamic Quantum         | " << std::left << std::setw(53) << (std::to_string(analysis.dynamic_quantum_ms).substr(0, 4) + " ms") << " |\n";
    std::cout << "| Average Waiting Time    | " << std::left << std::setw(53) << (std::to_string(perf.avg_waiting_time_ms).substr(0, 6) + " ms") << " |\n";
    std::cout << "| Average Response Time   | " << std::left << std::setw(53) << (std::to_string(perf.avg_response_time_ms).substr(0, 6) + " ms") << " |\n";
    std::cout << "| Average Turnaround Time | " << std::left << std::setw(53) << (std::to_string(perf.avg_turnaround_time_ms).substr(0, 6) + " ms") << " |\n";
    std::cout << "| CPU Utilization         | " << std::left << std::setw(53) << (std::to_string(perf.cpu_utilization_pct).substr(0, 5) + " %") << " |\n";
    std::cout << "| Disk Throughput         | " << std::left << std::setw(53) << (std::to_string(perf.disk_throughput_ops_per_sec).substr(0, 5) + " ops/sec") << " |\n";
    std::cout << "+-------------------------+-------------------------------------------------------+\n\n";
}

void print_comparison_table(const FrameworkPerformance& trad, const FrameworkPerformance& wacds) {
    std::cout << "\n=========================================================================================\n";
    std::cout << "               TRADITIONAL SCHEDULING VS PROPOSED WORKLOAD-AWARE FRAMEWORK               \n";
    std::cout << "=========================================================================================\n";
    std::cout << std::left << std::setw(28) << "METRIC"
              << std::setw(25) << "TRADITIONAL (STATIC)"
              << std::setw(25) << "WORKLOAD-AWARE"
              << "IMPROVEMENT\n";
    std::cout << std::string(89, '-') << "\n";

    auto row = [](const std::string& name, double b, double w, const std::string& unit, bool lower_is_better = true) {
        double diff = lower_is_better ? ((b - w) / b * 100.0) : ((w - b) / b * 100.0);
        std::cout << std::left << std::setw(28) << name
                  << std::setw(25) << (std::to_string(b).substr(0, 6) + " " + unit)
                  << std::setw(25) << (std::to_string(w).substr(0, 6) + " " + unit);
        if (diff > 0) {
            std::cout << "\033[32m+" << std::fixed << std::setprecision(1) << diff << "%\033[0m\n";
        } else {
            std::cout << std::fixed << std::setprecision(1) << diff << "%\n";
        }
    };

    row("Average Waiting Time", trad.avg_waiting_time_ms, wacds.avg_waiting_time_ms, "ms", true);
    row("Average Response Time", trad.avg_response_time_ms, wacds.avg_response_time_ms, "ms", true);
    row("Average Turnaround Time", trad.avg_turnaround_time_ms, wacds.avg_turnaround_time_ms, "ms", true);
    row("CPU Utilization", trad.cpu_utilization_pct, wacds.cpu_utilization_pct, "%", false);
    row("Disk Throughput", trad.disk_throughput_ops_per_sec, wacds.disk_throughput_ops_per_sec, "ops/sec", false);
    row("Disk Head Travel (HDD)", trad.total_head_movement_tracks, wacds.total_head_movement_tracks, "tracks", true);
    row("Total Execution Makespan", trad.total_makespan_ms, wacds.total_makespan_ms, "ms", true);
    std::cout << "=========================================================================================\n\n";
}

static std::vector<FrameworkProcess> load_processes_from_file(const std::string& path, StorageType& out_storage) {
    std::ifstream in(path);
    std::vector<FrameworkProcess> procs;
    if (!in.is_open()) return procs;

    std::string line;
    if (std::getline(in, line)) {
        if (line.find("ssd") != std::string::npos || line.find("SSD") != std::string::npos) {
            out_storage = StorageType::MODERN_SSD;
        } else {
            out_storage = StorageType::TRADITIONAL_HDD;
        }
    }

    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        std::string field;
        std::vector<std::string> parts;
        while (std::getline(iss, field, '|')) {
            parts.push_back(field);
        }
        if (parts.size() < 9) continue;

        FrameworkProcess p;
        p.pid = std::stoi(parts[0]);
        p.name = parts[1];
        p.arrival_time_ms = std::stod(parts[2]);
        p.cpu_burst_ms = std::stod(parts[3]);
        p.remaining_cpu_ms = p.cpu_burst_ms;
        p.priority = std::stoi(parts[4]);
        p.has_disk_io = (std::stoi(parts[5]) != 0);
        p.disk_track = std::stoi(parts[6]);
        p.disk_io_ms = std::stod(parts[7]);
        p.remaining_io_ms = p.has_disk_io ? p.disk_io_ms : 0.0;
        p.is_interactive = (std::stoi(parts[8]) != 0);
        procs.push_back(p);
    }
    return procs;
}

int main(int argc, char* argv[]) {
    bool json_only = false;
    std::string input_file;
    StorageType storage = StorageType::TRADITIONAL_HDD;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "ssd") {
            storage = StorageType::MODERN_SSD;
        } else if (arg == "--json") {
            json_only = true;
        } else if (arg == "--input" && i + 1 < argc) {
            input_file = argv[++i];
        }
    }

    std::vector<FrameworkProcess> processes;
    if (!input_file.empty()) {
        processes = load_processes_from_file(input_file, storage);
    } else {
        processes = WACDSEngine::create_user_10_process_preset();
    }

    WACDSEngine engine(storage);
    engine.set_workload(processes);

    if (json_only) {
        FrameworkPerformance perf_trad, perf_wacds;
        engine.run_comparative_evaluation(perf_trad, perf_wacds);
        std::cout << engine.export_full_comparison_json(perf_trad, perf_wacds);
        return 0;
    }

    fs::create_directories("results");

    std::cout << "=================================================================================\n";
    std::cout << "  Development of a Workload-Aware CPU and Disk Scheduling Framework             \n";
    std::cout << "  Improving Resource Utilization & Reducing Response Time in Data Center OS      \n";
    std::cout << "=================================================================================\n\n";

    std::cout << "[*] Initializing WACDS Engine with Storage: " << storage_type_to_string(storage) << "\n";
    std::cout << "[Step 1] Ingested " << processes.size() << " heterogeneous processes (CPU-intensive, I/O, Interactive, Batch).\n";

    // Step 2 & 3 & 4: Analyze Workload and Select CPU & Disk Policy
    AnalysisResult analysis = engine.analyze_and_select_policy();
    std::cout << "[Step 2] Workload Analysis: Detected " << workload_category_to_string(analysis.detected_workload) 
              << " (I/O Ratio: " << std::fixed << std::setprecision(1) << (analysis.io_ratio * 100.0) << "%)\n";
    std::cout << "[Step 3] CPU Scheduling: " << cpu_algorithm_to_string(analysis.selected_cpu_algo) << "\n";
    std::cout << "         Reason: " << analysis.cpu_selection_reason << "\n";
    std::cout << "[Step 4] Disk Scheduling: " << disk_algorithm_to_string(analysis.selected_disk_algo) << "\n";
    std::cout << "         Reason: " << analysis.disk_selection_reason << "\n";

    // Step 5, 6, 7: Comparative Execution & Performance Measurement
    FrameworkPerformance perf_trad, perf_wacds;
    engine.run_comparative_evaluation(perf_trad, perf_wacds);

    std::cout << "\n[Step 6 & 7] Simulation Complete. Evaluated Performance Metrics:\n";
    print_user_requested_table(analysis, perf_wacds);
    print_comparison_table(perf_trad, perf_wacds);

    // Export JSON trace for dashboard
    std::string json_trace = engine.export_full_comparison_json(perf_trad, perf_wacds);
    std::ofstream out("results/simulation_trace.json");
    out << json_trace;
    out.close();
    std::cout << "[+] Saved execution trace to results/simulation_trace.json\n";

    return 0;
}
