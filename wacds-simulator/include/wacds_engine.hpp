#pragma once

#include "wacds_core.hpp"

class WACDSEngine {
public:
    WACDSEngine(StorageType storage_type = StorageType::TRADITIONAL_HDD);

    // Step 1: Workload Generation / Ingestion
    void set_storage_type(StorageType st);
    void set_workload(const std::vector<FrameworkProcess>& processes);
    static std::vector<FrameworkProcess> create_user_10_process_preset();
    static std::vector<FrameworkProcess> create_cpu_intensive_preset();
    static std::vector<FrameworkProcess> create_io_intensive_preset();
    static std::vector<FrameworkProcess> create_interactive_preset();

    // Step 2 & 3 & 4: Analysis & Policy Selection
    AnalysisResult analyze_and_select_policy();

    // Step 5: Execute Simulation with Coordination
    void run_simulation(bool workload_aware = true);

    // Step 6: Get Performance Metrics & Execution Trace
    FrameworkPerformance get_performance() const;
    const std::vector<GanttSlice>& get_gantt_trace() const;
    const std::vector<FrameworkProcess>& get_processed_tasks() const;

    // Step 7: Compare Traditional vs Workload-Aware
    void run_comparative_evaluation(
        FrameworkPerformance& out_traditional,
        FrameworkPerformance& out_wacds
    );

    // JSON export for Dashboard Visualization
    std::string export_simulation_json() const;
    std::string export_full_comparison_json(
        const FrameworkPerformance& trad,
        const FrameworkPerformance& wacds
    ) const;

private:
    StorageType storage_type_;
    std::vector<FrameworkProcess> input_processes_;
    
    // Runtime execution outputs
    AnalysisResult current_analysis_;
    std::vector<FrameworkProcess> active_processes_;
    std::vector<GanttSlice> gantt_trace_;
    FrameworkPerformance performance_;
    
    double calculate_disk_service_time(int current_track, int target_track, double base_io_time, double& out_seek_distance);
};
